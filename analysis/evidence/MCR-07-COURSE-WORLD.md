---
title: "MCR-07 Course World Evidence"
summary: "MCR-07 course resources, tile renderer, scene lists, face-table queries, raster comparison, and remaining environment work."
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

The primary MCR-07 objective is still open. The native viewer opens in the
camera-aligned raster composed from DAT course tiles and uses the observed
camera states for A1-A3. `V` opens the inferred low-angle 3D view; `G` switches
to the higher survey preset. `--free-camera` starts in survey. The 3D view
uses the decoded height field and source tiles, with the indexed DAT face
surface textured by the inferred face-to-road fit. It exposes 35 confirmed
Liga A-G stages, five per Liga. Its 3D reset pose frames the linked raster
location from an oblique
camera facing across the
shorter inferred map axis on non-square maps. This heading is a navigation heuristic,
not an original camera state. WASD, Q/E, and mouse-look allow movement through
the scene; coordinate axes start hidden. Tile placement remains inferred. The
bounded parser still accepts 50 static selector-table candidates. At the
captured resource 0, 1 and 2 cameras, the corrected native compositor matches
each original background target at 294,400/294,400 RGB565 pixels. These are
three individual camera-state comparisons, not a complete rendering match.
Per owner confirmation, each
Liga has five stages; accepted UI, race-capture, and DAT-read evidence covers
exactly stages 1–5 for Liga A–G. Repeated selector captures show animation on
the same circuit preview and do not establish additional stages.

Portable C++ decodes the course-map row/cell index, a tile pattern, its
working-color buffer, and a full RGB565 tile. All 50 static selector-table
candidates pass the bounded map and geometry parser. Two course-0 map cells
match the first captured clipped and full tile patterns byte-for-byte. The
standalone tile path matches its decoded prefix, working colors, both lookup
tables, 256 full-tile pixels, and 99 pixels from one clipped edge tile. The
default 16-entry palette swizzle is reconstructed from the scene-owner
constructor and compared with the runtime helper bytes. RGB565 channel masks
resolve to the captured helper shifts and widths. Other pixel formats, clip
bounds, camera states, complete selectable-track coverage, and original/native
capture pairs remain open.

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

**Observed:** vehicle update code reaches the 28-byte indexed face records
through candidate collection and triangle tests. `FUN_004117c0` passes course
face candidates and the course vertex table into collision and ground-contact
helpers; when no face qualifies, the path samples the separate height grid.
`FUN_0040ab00` also reads the face and vertex tables while updating entity
transform state. These are positive physics/query consumers. The generic
scene dispatcher and sampled active-race queues do not connect those face
pointers to a draw call. The selected vehicle mesh uses separate vertex and
face buffers. A later type-2 record was traced to a runtime table slot created
and updated alongside per-car state; its exact visual role and asset source
remain unresolved.

**Inference:** the indexed face table supports collision and ground queries.
Its exclusive role is not proven, because aliased or indirect renderer uses
have not been ruled out. The observed visible road, terrain, and trackside
background comes from the course tile raster. The sampled type-2 pixel store
comes through a car-associated runtime object table, not directly from the
course-face table; the rendered object category is still unknown.

**Unverified:** whether the 28-byte face table has any additional visual
consumer, the asset/model/material dependency and rendering role of the
runtime type-2 records, the source resources and placement of scenery beyond
the tile-map raster and sampled vehicle, other clipped edges and
camera states, DirectDraw mask acquisition outside the captured RGB565 mode,
original materials and scenery outside the captured background,
selector-to-display name mapping, complete selectable-track coverage, and
original/native screenshot pairs for every identified track. The inferred
tile-map projection is not claimed to reproduce original 3D scene geometry.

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
RVA is VA minus `0x400000`. Earlier instruction and call-graph exports are
kept locally under ignored `analysis/raw/mcr07-ghidra/`. The 2026-11-06
Ghidra 12.1.2 session bundle for the scene-list and collision-consumer trace
is `analysis/raw/evidence-bundles/mcr07/mcr07-actual-render-path-20261106-v1.json`.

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
   stored sample grid. The native preview uses bilinear interpolation to
   subdivide its heightfield, but does not reproduce the helper's x87
   coordinate scaling, float-to-index behavior, or return contract.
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

## Face-table query path and scene-draw boundary

The course face table has an observed spatial-query path. Its relationship to
the visible course raster remains unproven.

**Observed in the pinned EXE** (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`):

- For resource 0, the canonical DAT entry is `(offset=3400, length=3088384)`.
  The course payload's face array starts at relative offset `0x2d33f4`, or
  archive offset `0x2d413c`. Face 0 begins with signed words `(0, 1, 2, 32)`.
  Its first three words select vertices `(-0.6208971, -2.25, 0)`,
  `(0.3791029, -2.25, 0)`, and `(-0.6208971, -2.75, 0)`. Face 1 selects
  `(2, 1, 3)` and shares two of those vertices. These are source values, not a
  runtime-selected face or a material assignment.
- `FUN_0044c640` (RVA `0x4c640`) converts the first two query coordinates to
  bounded face-grid indices, then reads the cell's face-index list. At VAs
  `0x44c6b8–0x44c6cf`, it expands each 16-bit face index through the 28-byte
  face base at object `+0x3854` and writes candidate pointers at `+0x3858`.
  `FUN_00421d70` calls it at VA `0x421db4` with each sample point from the
  owner array at `+0x83dc`.
- In `FUN_00421d70` (RVA `0x21d70`), the first three signed face words select
  three XYZ vertices. The loop at VAs `0x421df2–0x421e48` tests the sample
  against all three directed triangle edges. If it passes, the caller invokes
  `FUN_00409ee0` at VA `0x421e65` with that face, the vertex array, and the
  sample's first two coordinates. It compares the returned float with the
  sample's third coordinate at `0x421e7e–0x421e8e`, then stores the selected
  face byte at `+0x0c` into the sample record at `+0x1a` (`0x421ed7–0x421ee3`).
- The `FUN_00409ee0` x86 body (RVA `0x9ee0`) reads the same indexed XYZ
  vertices and derives a float from the supplied first two coordinates. The
  caller's comparison supports interpreting this as a candidate third-axis
  value, but no live sample or output value was captured.
- `FUN_0044c4c0` collects candidate faces over a bounded grid rectangle. At
  VAs `0x44c5be–0x44c5d6`, it tests and sets a byte at face `+0x10` while
  collecting pointers at object `+0x3858`; the normal exit clears those bytes
  at `0x44c616–0x44c628`. Its caller `FUN_004201b0` invokes it at
  `0x42031d`, then passes the returned candidate count to `FUN_0040a0a0` and
  `FUN_00409650`. The transient byte is an observed query side effect; its
  wider meaning is unknown.
- The lookup builder `FUN_0044d300` (RVA `0x4d300`) calls `FUN_0044c640` at
  `0x44d370` for a 64×64 set of sample positions. At `0x44d3b2–0x44d3b7`, it
  tests face word `+0x06` as signed; only a negative value enters its three
  edge-side checks. This gives the fourth signed word an observed query role,
  but does not identify it as winding, material, or a normal flag.
- The view renderer follows a separate path in the analyzed frame function.
  `FUN_004215c0` calls the tile raster `FUN_0044bd80` at VA `0x421718` or
  `0x42176e`, then calls the generic object submission function
  `FUN_00423c50` at `0x421880`. Its Ghidra dossier
  (`ev_07d90aae37b8284343c5d2aa3542ebf53b06717c1e43f3294c53c8458a06f745`)
  shows the course visibility-map helper at `this+0x414` feeding
  `FUN_0044c0c0` and type-specific object renderers. This body has no observed
  direct access to the course vertex/face arrays or call to their spatial
  query functions. That does not exclude a downstream or separate draw path.

The x86 disassembly commands for these boundaries are reproducible against
the pinned local executable:

```sh
objdump -d -Mintel --start-address=0x44c640 --stop-address=0x44c6f0 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x44c4c0 --stop-address=0x44c640 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x44d300 --stop-address=0x44d4fc original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x421d70 --stop-address=0x421f0c original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x409ee0 --stop-address=0x40a0a0 original/asphalt-duell/AsphaltDuell.exe
```

**Inferred:** this table supports course-space candidate lookup and point-to-face
sampling. For resource 0 face 0, every point inside the projected triangle has
third coordinate 0 by its three source vertices. This analytical example does
not establish that the original selected face 0 in a particular frame.

**Observed in one isolated runtime:** after the canonical EXE/DAT/ISO hashes
and the headless isolation smoke passed, the recorded menu route reached the
course selector. At 95 seconds the captured screen showed `Wähle eine Strecke`
and the first course selection. The GDB entry probe hit `FUN_00421d70` for
selected course resource 0, with owner `0x1f715c`, course object `0x1fb61c`,
vertex table `0x24be338`, and face table `0x24befcc`. The runtime sample count
at owner `+0x83e4` was zero, so this call supplied no point coordinates and
selected no face. Its sample-array pointer was `0x24ba27b`; the probe did not
dereference it because the count was zero. The entry log and generated GDB
commands are retained under
`analysis/raw/runtime-traces/mcr03/followup/20261105T085935Z-2245551/`.

The probe detached at function entry. An attempt to single-step through this
call caused a GDB internal assertion, so the function return was not captured.
Static x86 at `0x421d8b–0x421da3` tests the zero count and takes the early
return at `0x421ef8`; `mov al,1` at `0x421efb` means a successful return is
**inferred from instructions**, not observed dynamically. After the scheduled
course confirmation, the 115-second isolated capture showed a Wine debugger
program-error dialog, and this debugger-assisted run did not capture a clean
active race frame. Its cause is unresolved. A separate no-debug run below
reached active racing near the start line, so this result does not establish a
general failure to start a race.

For a bounded repeat with the opt-in entry probe and recorded menu route:

```sh
MCR03_TIMEOUT_SECONDS=125 MCR03_CAPTURE_DELAY_SECONDS=115 \
MCR03_CAPTURE_SCREEN=1 bash analysis/scripts/run-mcr03-wine.sh \
  --skip-trailer-after 15 \
  --click-after 37 82 110 --click-after 39 82 110 \
  --click-after 47 82 398 --click-after 49 82 398 \
  --click-after 56 530 410 --click-after 58 530 410 \
  --click-after 65 443 449 --click-after 67 443 449 \
  --click-after 78 530 373 --click-after 81 530 373 \
  --click-after 92 438 432 --capture-at 95 \
  --click-after 103 443 449 \
  --trace-course-point-query-before-race 75 45 \
  '/run/media/nerver/Asphalt Duell'
```

The dedicated option is headless-only and runs the standard isolation smoke
before launching Wine. It records at most the first 16 sample records and
detaches at the first `FUN_00421d70` entry to avoid the GDB resume failure.
No screenshot or other runtime capture from this run is tracked.

**Unverified:** non-empty runtime samples, selected face indices, the exact
semantics of the face byte at `+0x0c`, the full meaning of the fourth word, and
any draw call that consumes these course faces. The separate generic object
queues may draw track scenery from other data; their resource source and
relation to this course face table remain unknown.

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
indices with signed division by 16 rounded toward zero. The x86 sequence uses
`CDQ`, masks the sign extension to `0xf`, adds that bias, then arithmetic-
shifts by four; this differs from mathematical floor for negative values. The
same pattern calculates inclusive last indices at `0x44be04–0x44be27`. The y row range is clamped to
`0..511` at `0x44bdeb–0x44be37`. Row bounds and row pointers are read from the
loader-built object at `0x44be8d`, `0x44becf`, and `0x44bf41–0x44bf63`; cell
entries are selected by `column - minimum`. Fully contained 16×16 tiles call
`FUN_00406f10` at `0x44bfab`, while edge tiles use `FUN_00406f50` at
`0x44c034`. The address arithmetic implies a screen origin of
`(tile_column * 16 - camera_x, tile_row * 16 - camera_y)` for the observed
viewport. The portable compositor in
`src/render/asphalt_duell_course_tile_map_renderer.cpp` follows this traversal,
uses signed resource header word 2 for the pattern lookup, and uses the
captured RGB565 masks for format-field resolution. It writes a packed 640×460
RGB565 surface. The native viewer retains this partial raster behind `V` and
supports 16-pixel panning. Headless captures for all 50 candidate IDs use the
same default camera; some have unfilled black map regions. The ignored PNGs,
manifest, and contact sheet are under
`analysis/raw/mcr07/candidate-raster-captures/`. The pixel-format masks are
still fixed to the one observed display mode. Candidate-table membership does
not establish UI selection or complete scene coverage.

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

## Portable raster comparison

The 640×460 `mcr07-course-render-target.rgb565` in run
`20261105T042318Z-2116696` was captured after `FUN_0044bd80` and before the
generic scene pass. At camera `(5143,1925)`, the portable compositor produced
293,081 exact pixels out of 294,400 (99.5526%); 1,319 pixels differ.
Differences occur in 67 tile cells and are concentrated in cells whose
compressed pattern has a nonzero prefix-word count. The first mismatch is at
`(548,6)` (`0xffff` portable, `0x0020` captured). This observation does not
identify the responsible operation, and no additional original-runtime run
was used to isolate it.
The corresponding original screenshot is from the course-selection UI, not a
race frame; it establishes the course background at this render call, not
vehicle, HUD, or complete scene-object parity.

Reproduce the full RGB565 comparison with the local canonical DAT and ignored
capture directory. The command also writes the portable PPM and raw RGB565
surface under `analysis/raw/`. Exit status 0 now confirms the 294,400-pixel background match described above; it does not establish full-scene parity.

```sh
build/dev/mcr_course_tile_map_renderer_tests \
  --runtime-compare extracted/asphalt-duell/datfile.dat \
  analysis/raw/runtime-traces/mcr03/followup/20261105T042318Z-2116696 \
  analysis/raw/mcr07/course0-native-replay.ppm
```

The native viewer now opens on this camera-aligned raster path;
`--free-camera` starts in the textured course-surface view (`--diagnostic`
remains an alias). See [MCR-07 native course viewer](../../docs/MCR-07-TRACK-WORLD-VIEWER.md)
for build and control details.

The signed tile-index arithmetic and these two map-cell correlations are
verified for this function state. Other camera positions, clipped edges,
lookup-input initialization, and fidelity beyond this one full-frame
comparison remain open.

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

The helper-level comparisons verify one captured input state, one full tile,
and one top-left clipped tile. The portable course compositor additionally
matches 293,081 pixels in one 640×460 runtime target. Its course parameter is
read from resource header word 2; its RGB565 masks remain the captured
`f800/07e0/001f` values rather than being acquired from DirectDraw. Auxiliary
initialization in `FUN_004070a0`, the cause of remaining mismatches, clip cases
beyond the captured edges, and additional camera positions remain incomplete.
The native viewer displays the composed raster and retains the diagnostic
geometry view; this does not establish a complete original scene match.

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
geometry-preparation audit. The native viewer now loads all 50 candidates and
captures their partial tile raster at a shared default camera; some outputs
contain unfilled black regions. This is not a complete-scene comparison or a
UI mapping. The per-candidate matrix is
in [MCR-07 track inventory](MCR-07-TRACK-INVENTORY.md).

## Canonical decode results

| DAT ID | Resource length | Grid | Height range | Vertices | Face records | Geometry metadata |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 0 | 3,088,384 | 64 x 64 | `[-0.425, 1.2813653]` | 268 | 270 | half extent 15; grid 32; cell 0.9375 |
| 1 | 4,026,544 | 64 x 64 | `[-0.1798077, 1.2924515]` | 458 | 558 | half extent 15; grid 32; cell 0.9375 |
| 2 | 3,430,440 | 64 x 64 | `[-1.1442307, 1.1745133]` | 452 | 542 | half extent 15; grid 32; cell 0.9375 |

Every first-three face index is signed, nonnegative, and within its resource's
vertex count. Earlier viewer builds displayed the partial tile-map raster by
default and retained a diagnostic height-field/triangle view. That earlier 3D
view used a false-color height ramp, generated display normals, a fixed orange
triangle color, axes, and a diagnostic camera. Those choices aid inspection
and are not recovered original rendering behavior.

## Native viewer and visual evidence

Build target: `mcr_track_viewer`. The viewer opens the user's local canonical
DAT path and accepts only the 35 confirmed Liga A-G resources, 0–34. It shows
the resource ID, byte size, grid and mesh counts, elevation range, and graphics
implementation. The default view is the camera-aligned raster; `V` switches to
the inferred textured-heightfield survey (`--free-camera` starts there). Arrow
keys pan the raster by 16 pixels. In the world view, WASD moves the camera,
Q/E moves vertically,
right-mouse turns the view, Shift moves faster, and R resets the camera. Keys
0–9 select resources directly; comma and period browse adjacent Liga stages;
`K` opens the clickable 7-by-5 A-G stage selector. F toggles wireframe, H the
heightfield/source-grid, M DAT course faces, and X axes; Escape quits.

The ignored native captures produced during this milestone include
`analysis/raw/mcr07-ghidra/track0-default.png`, `track0-alt.png`,
`track1-default.png`, and `track2-default.png`, plus the 50-candidate raster
batch under `analysis/raw/mcr07/candidate-raster-captures/`. Track 0 was
inspected from the default and an alternate pose; resources 1 and 2 show
distinct height-field and triangle layouts. The PR uses GitHub-hosted
attachments for the resource-0 comparison; the local capture files are not
committed.

Representative resource-0 original-game screenshot:
`analysis/raw/runtime-traces/mcr03/followup/20261103T134051Z-1461740/screen.png`.
It depicts the lush initial race environment. Resource 1's run capture shows
the distinct desert course. The screenshots provide course identity and visual
context. They are not paired frame-for-frame with the native viewer. Separately,
the 640×460 course background target from run
`20261105T042318Z-2116696` is compared with the portable compositor at one
captured camera state; the rest of the race scene and other tracks remain
unmatched.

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
  --track 0 --raster-view --capture analysis/raw/mcr07/track0-default.ppm
```

Repeat with any candidate ID from 0–39 or 41–50; use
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
reconstructed. The course raster matches most pixels for one captured
background state but still has 1,319 differences. The 3D output is a
diagnostic spatial visualization, not an original-renderer match. No vehicle
physics, race behavior, texture or additional scenery reconstruction was
added.

The sole queued mesh is now attributed to the selected vehicle (DAT 261, row 2,
variant 8) from the geometry and material comparisons below. Next steps are to
connect its placement to the native course background, capture a non-empty live
point/face sample, inspect additional queue states for separate scenery,
isolate the remaining tile-color differences, verify more clipped-draw and
camera cases, correlate selector rows with visible names, determine the full UI
inventory, and capture original/native pairs for every identified track.
MCR-07 remains in progress until inventory coverage and comparison requirements
are met.

## Active-race runtime captures (2026-11-05)

**Observed in a no-debug isolated run:** run
`20261105T091404Z-2247967` verified the canonical ISO SHA-256
`13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`, EXE
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
and DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. The
headless isolation smoke passed. Its 115-second `screen.png` has SHA-256
`a7bca8bab67fb8061606001454e621b0b0d2192b172b0c937b89e324210b9ea8` and
shows the course road, start gantry, yellow car, roadside scenery, lap
indicator, and advancing race timer. This establishes one original active-race
frame near the start line; it does not show vehicle movement or a native-render
comparison. The bounded Wine process ended with status 124 as configured,
without a debugger dialog in this capture.

Reproduce the no-debug route and capture:

```sh
MCR03_TIMEOUT_SECONDS=125 MCR03_CAPTURE_DELAY_SECONDS=115 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --click-after 92 438 432 --capture-at 95 \
    --click-after 103 443 449 \
    '/run/media/nerver/Asphalt Duell'
```

**Observed in one active-race debugger trace:** run
`20261105T092120Z-2249268` passed the same canonical hash checks and the
headless isolation smoke. The race-clock gate passed at runner seconds 106,
109, 112, and 130, with 271, 143, and 2,859 changed pixels in the HUD clock
region. No driving input was sent. At the first generic scene render call
(VA `0x421880`), `FUN_0044c0c0` (RVA `0x4c0c0`, entry VA `0x44c0c0`) was
called for course/map object `0x1fb61c`; its observed return had EAX `0x15`
and the bounded row output recorded six words in row slot 0.

At the first `FUN_00423c50` scene call, the `depth_sorted` queue contained
one node (`0x1fffec`): type 0, group 0, position `(5463,2155,-21591)`,
renderer `0x20bbeac`. That renderer was mode 1, with 198 vertices at
`0x20bc194` (stride 28) and 318 faces at `0x20c43fc` (stride 52). The
`unflagged` queue was empty. The same course object exposed 268 vertices at
`0x24be338` and 270 faces at `0x24befcc`; neither renderer table pointer
matched the course-object pointer.

**Vehicle resource attribution:** the raw report
`runtime-race-renderer-visibility-probe.json` records the live model row as 2
and maps its 13 variants to DAT IDs 253–265. Its vertex comparison identifies
resource 261 (variant 8): the first 134 live body vertices are an exact
coordinate translation of the DAT source vertices by `(0,138,0)`. The remaining
64 live vertices match the generated four-wheel source profile within one
coordinate unit; all 64 group markers match. Each of the seven live texture
descriptor samples matches variant 8 exactly. These geometry and material
matches support attributing the sole queued mesh to the selected vehicle.
They do not establish a separate course-scenery submission: none was present
in this captured queue, and the course object's own tables remain distinct.
The trace also recorded one mode-1 textured-face sample and a resolved RGB565
target write.

**Static dispatch cross-check:** in the pinned executable,
`FUN_00423c50` (RVA `0x23c50`) dispatches the type-0 case to
`FUN_004137a0` at VA `0x4242c8` (RVA `0x242c8`). `inspect_native_instruction`
decoded that instruction as bytes `e8 d3 f4 fe ff`, a direct `CALL` to VA
`0x4137a0` (RVA `0x137a0`), Evidence
`ev_ad01bff0a59ff35bf92f08111da49b244aa8a0831637d66567ce80868a95bba4`.
The mode-1 projection and scanline/resolve path is documented in the
[MCR-06 vehicle evidence](MCR-06-VEHICLE-APPEARANCE.md), including its known
frame-matching limits. The runtime type-0 entry therefore reaches the original
projected-mesh path; this does not mean the native course viewer draws the car.

The trace used the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The relevant generic-scene entry is `FUN_00423c50` (RVA `0x23c50`, entry VA
`0x421880`); its dispatch still does not read the course face pointers at
`+0x3850/+0x3854`. The debugger-assisted trace later displayed a Wine
program-error dialog, after the call and queue data had been captured.

The entry frame was captured at the breakpoint with SHA-256
`187c6509d75f69a7911a433ebc0d1efc9a4afdaa73c73e791fd920292e65b03b`.
The debugger-assisted run later displayed Wine's program-error dialog, so
this trace establishes the call and queue state up to the breakpoint. The
clean no-debug screenshot above supplies the race-frame observation.

Reproduce the bounded active-race trace:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' \
  --course initial --trace-map-call-entry \
  --map-call-entry-after-runner-second 106
```

## Active-race background target and scene lists (2026-11-05)

**Static call order in the pinned EXE:** `FUN_004215c0` calls the course tile
renderer `FUN_0044bd80` at VAs `0x421718` and `0x42176e`, then calls the generic
scene pass `FUN_00423c50` at `0x421880`. `FUN_0044bd80` calls the full and
clipped tile helpers at `0x44bfab` and `0x44c034`. Evidence IDs are
`ev_0ee71939b4bc0c2a3174bec71a8c2b2d4cc58c9788bb6353d98706be1641595d`
(orchestrator pseudocode),
`ev_c24e860faefef18a42944849bb00e4f01f2f391ae76e13d16fbb5dbe98180cfe`
(call-site assembly),
`ev_4f752e13cdb1dfcaa45a4d896b22eed1b11a14ec8240e960b95bad7fa08344bb`
(tile-renderer pseudocode), and
`ev_f0dd789b0c6baa0f734b1dd75828c35c2b73b702df058a8e058c1a86914e7e37`
(tile-helper call assembly). `FUN_00423c50` reads list heads at scene offsets
`+0x1ac04` (`0x423dbc`, `0x42410a`), `+0x1ac0c` (`0x423ec5`), and `+0x1ac08`
(`0x424093`); assembly evidence is
`ev_7903b290185c22fd502f4558ccadd524a7ab5bf83adf34b23001e2fecb166032`.
All findings use EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

**Observed in isolated active-race run** `20261105T113016Z-2313413`: the
canonical ISO, executable, and DAT hashes matched; the Xvfb isolation smoke
passed; the race-clock gate passed; no driving input was sent. At the first
generic-scene call, the bounded recorder captured the target pointer
`0x2d20020` with pitch 640 for 480 rows (614,400 bytes; SHA-256
`20c22fb2e082d51100bf406cb5961a0fa4b15efeb2c220cc3ace26427af31846`). Its
first 460 rows have SHA-256
`d98c998942880dab8e1b226ab7c64e2f0b3c48736ee2e0fb72e5da8618eac691`, exactly
matching the earlier original course-0 background target from run
`20261105T042318Z-2116696` (294,400/294,400 RGB565 words). The native course-0
output matches those active-race target words at 293,081/294,400 pixels
(99.5526%); 1,319 pixels differ across the same 67 tile cells. This is a
direct original/native comparison of the environment raster at one captured
state. The selected loader ID and UI row/slot remain unobserved in this run;
the cross-run match establishes output identity, not selector identity.

At that scene call, the list head at `+0x1ac04` contained one type-0 mesh
(`0x20bbeac`, 198 vertices, 318 faces); the heads at `+0x1ac0c` and `+0x1ac08`
were null. The mesh matches the previously attributed selected vehicle; the
course object's 268-vertex and 270-face tables remain separate. The target
capture and list-head observations are in the run's ignored
`map-call-entry.log` and
`map-call-scene-target-before-generic.rgb565`. The capture supports the
background tile raster as the visible road/terrain/trackside layer before
generic object submission. It does not establish that the 28-byte face table
has no other role, nor does it reconstruct the car, HUD, every camera state,
or all selectable tracks.

The GDB recorder now includes the previously omitted `+0x1ac08` list and dumps
the bounded pre-generic target. The reproduction command above produces these
files; the Wine process ends with status 124 under its configured timeout.

## Nonzero-prefix tile capture attempt (2026-11-06)

Run `20261106T000916Z-2621579` attempted to capture the first full tile whose
encoded pattern has a nonzero prefix count. The private Xvfb/Xauthority smoke
passed. The active-race clock gate observed changes `[318,360]`, and the
frame-body/generic-scene breakpoints reported raw course resource 0. The
debugger then hit GDB's internal `finish_step_over` assertion at
`gdb/infrun.c:6830` before a `FUN_0044bd80` map entry or tile-pattern entry was
observed. The runner ended with Wine status 1; no nonzero-prefix pattern,
working-color buffer, rendered target, or race screenshot was captured.

The launch ISO hash was `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`;
the pinned EXE and DAT hashes matched before and after the run. The GDB error
output remains under the ignored run directory; the temporary prefix filter
was not retained in the tracked helper. This is a debugger failure, not
evidence that the game skips its course map or that portable prefix handling
is wrong.

## Follow-up debugger attempts (2026-11-06)

Four more bounded runs passed the private Xvfb/Xauthority smoke and preserved
the pinned EXE and DAT hashes, but none captured a nonzero-prefix tile:

- In run `20261106T003525Z-2627062`, a temporary `scheduler-locking on`
  setting allowed GDB to install its breakpoints but produced no application
  breakpoint before the 65-second GDB timeout.
- Runs `20261106T003930Z-2628330` and `20261106T004831Z-2631900` used the
  default scheduler setting. In both, the first two scheduled clicks occurred
  before the game window existed; GDB timed out without a course-map or tile
  entry.
- In run `20261106T004339Z-2629757`, the delayed clicks reached a frame whose
  generic-scene trace reported raw course resource 0. GDB then hit the same
  `finish_step_over` assertion at `gdb/infrun.c:6830`, before
  `FUN_0044bd80` or a tile entry.

These runs characterize the current debugger failure only. They do not
distinguish prefix decoding, clipped-tile handling, or RGB565 conversion as a
cause of the 1,319 pixel differences. **Inference:** the retries either
attached after the picker had drawn its course map or stalled before that
draw. A useful runtime capture needs a different stop mechanism and must
attach as the picker triggers the course-map renderer.

## Prefix-word remapping instruction cross-check (2026-11-06)

**Observed by disassembling the locally available pinned EXE** with
`objdump -d -Mintel --start-address=0x406da0 --stop-address=0x406ec2`;
EXE SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
In `FUN_00406da0` (RVA `0x6da0`), VA `0x406e91` sign-extends each prefix word.
VAs `0x406e99–0x406ea1` mask bits 0–13 for the halfword destination and branch
past the write for negative values. VAs `0x406ea6–0x406eb5` turn bit 14 into
the stored halfword `0` or `0xffff`. This agrees with the portable handling in
`src/render/asphalt_duell_tile_renderer.cpp`.

**Inference:** the per-word prefix remapping rule implemented by the viewer
matches this instruction sequence. That does not verify the decoded bitstream
for every nonzero-prefix pattern, its runtime inputs or the later RGB565
conversion for those patterns, so it does not explain or close the 1,319
full-frame differences.

## Scene-list producer and software draw path (2026-11-06)

This static trace uses the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` with
REA/Ghidra 12.1.2. The complete retained session bundle is the ignored file
`analysis/raw/evidence-bundles/mcr07/mcr07-actual-render-path-20261106-v1.json`.

`FUN_004215c0` calls the course tile pass and then `FUN_00423c50`; the frame
path calls `FUN_00423a20` before scene submission. Its resolved callers include
`FUN_004215c0` (call-graph Evidence `ev_e6ceb0db713ad10401b3a0df98ef8ea7cfc8858cd5a0786a89d0971916e9a99c`).
In `FUN_00423a20` (RVA `0x23a20`), category arrays at owner offsets `+0xa54`,
`+0x1b84`, `+0x88e4`, `+0x91a4`, and `+0xd024` are tagged with types 0–4,
respectively, then projected through `FUN_00423910` and linked by
`FUN_00424610` (pseudocode Evidence `ev_2db3b37ff74ac5adb645a84a2d5d30d2c907327f452f5b6cb37f222a58a280ae`,
instruction Evidence `ev_aa3d385194488022dd409d79e7e1a706e32ed935823e622ff50a7f83decc40a8`).
`FUN_00423910` writes projected x/y/depth fields after float-to-integer
conversion and screen-coordinate clamping (Evidence
`ev_f37c75dc7bcaee49ca7e17fb9839a92cc5518125da7cfa9554a51d205cfdbc96`).

`FUN_00424610` (RVA `0x24610`, pseudocode Evidence
`ev_3ce1e5becafa0197b020ddad26df3c2fc31e6e69917340eff564e05d712818f6`)
links eligible type-2 records to scene head `+0x1ac08`, other eligible records
to `+0x1ac0c`, and depth-sorts flagged records into `+0x1ac04`. In
`FUN_00423c50` (RVA `0x23c50`), the `+0x1ac0c` type-0 path reaches
`FUN_004137a0`; type 1 reaches the clipped indexed-bitmap path
`FUN_00401120`. The sorted `+0x1ac04` list has type-specific branches for
model geometry and several other renderers. The trace identifies the queue
and dispatch structure; it does not show that any of these arrays are
course-specific scenery sources. See pseudocode Evidence
`ev_e54b2f61698b53d0364cb3a9e7e639b6e824dc2598a2e166a31c1eaaacdaf204` and
resolved callees Evidence
`ev_fe985b5ec19abd30a848d44f492e460970f4fa847fe3de2f44f9f75db4c5ce4c`.

The type-0 model path in `FUN_004137a0` (RVA `0x137a0`, Evidence
`ev_6c410afb2d333ef2fe0ba4b4b5be71803424cd5d7df972910181c08e5d2ca22b`)
prepares projected face rows and calls `FUN_00413df0` (RVA `0x13df0`,
Evidence `ev_964a0b7ecd1cde99a6f732adbc70d401dc15ebd4f438273ec9495421adc802d4`).
That dispatcher selects textured or flat-color face paths. In
`FUN_004142e0` (RVA `0x142e0`, pseudocode Evidence
`ev_4c6c23f3926bf5194490629c6b1ae87b5f4bd47e433c81a5142dad0564aa24d7`),
the textured path walks polygon scanlines, samples indexed texture and
color-table data, and writes 16-bit output words. VA `0x414819` is the
halfword store to the destination span (assembly Evidence
`ev_36db83f834eac8ecadabecc345778a2b87c7693116a694e82b55b66608bde9bb`).
This establishes a software textured-polygon draw path for queued model
objects. It does not establish that the course face table feeds that path.
The clean movement trace in run `20261106T081422Z-2860383` captured one
type-0 vehicle-like mesh. A separate run `20261106T075234Z-2854122` captured
four type-2 records in list `+0x1ac08`; their resource source and rendered
content were not identified, and that debugger later hit an internal error.
Neither sample connects course-face pointers to the model draw path.

## Course face table: positive collision and ground-query consumers (2026-11-06)

`FUN_004117c0` (RVA `0x117c0`) collects candidate faces using
`FUN_0044c4c0`, then passes the course vertex pointer from `+0x3850`, the
candidate pointer from `+0x3858`, and the candidate count to two vehicle
collision/contact helpers. The instructions at VAs `0x411884–0x4118a2` call
`FUN_00412ad0`; VAs `0x4118b4–0x4118c5` call `FUN_00412190` (assembly
Evidence `ev_8da8120ff79553e6bdcffd9453890af3202ef4f44c3d845164df21019d579867`).

`FUN_00412190` (RVA `0x12190`) tests candidate triangle edges, selects a
ground height through `FUN_00412430`, and updates per-contact state through
`FUN_004128f0`. If no candidate qualifies, it calls `FUN_0044cf80` to sample
the course height field. The callsites are VAs `0x41225f`, `0x4123f1`, and
`0x412410` (pseudocode Evidence
`ev_aa773d80f9b37f66cd81de9a55db259a4395e631aed4e4ffeb03d92f6a564567`,
assembly Evidence `ev_f71275249405d510bb5bfd1e99e24ddf33548ebf4339d2bc3d6fc2b9b65d7712`).
`FUN_00412ad0` (RVA `0x12ad0`) checks movement against indexed face edges and
updates contact position/velocity; VA `0x412e35` calls the contact-state
helper `FUN_004128f0` (pseudocode Evidence
`ev_462f0785d82a1d1ca4828e4fd82c61739e8813c0c384cfe440f2734dd3df4427`,
assembly Evidence `ev_1b043b96d82e47d448e21a728e754077c0d90af3c8e4419005414e21592eb0fb`).

`FUN_0040ab00` (RVA `0xab00`) also reads the course face pointer at `+0x3854`
and vertex pointer at `+0x3850` (VAs `0x40ab9c` and `0x40aba2`), walks 28-byte
face records, and uses their vertex indices while updating entity transform
state (pseudocode Evidence
`ev_f1392a1332601f755e4deb2f7253db3c5a911e8b6f19bb3f91a221998d25e6fb`,
assembly Evidence `ev_3fa11f5ce2768c38bb2507ae142633cb0b95e4203318359436ff41727699ceda`).

A bounded scan for the exact little-endian dword encodings of offsets
`+0x3850` and `+0x3854` found references in the course loader, spatial lookup
helpers, `FUN_0040ab00`, and `FUN_004117c0` (Evidence
`ev_087ac089220290a5ca2c9e3fee2853e5d3211029ad0d2bdb0af48af259ed609e` and
`ev_5cdb6ade5a800f8f5a6a3d1d0269c03023686de99038a1ec7acdb7d84e266d72`).
The scan found no matching displacement byte pattern in `FUN_00423c50`,
consistent with its separate scene-list path. This byte scan can miss
register-relative or aliased accesses and is not proof that no other renderer
can consume the face table. No live candidate index or selected face has been
captured; its additional visual role remains open.

## Moving vehicle pose sample (2026-11-06)

Run `20261106T044427Z-2804639` used the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`;
the post-run checks matched both hashes. The isolated Xvfb smoke test passed.
The replayed route reached Liga G stage 1 (five stages per Liga); the race
start gate saw 63 green lamp pixels, two dark frames, and HUD clock changes
`(2829, 417)` before sending Win32 `SendInput` Up for 2,000 ms to the
`AsphaltDuell` window. It reached the active race after 39.92 seconds. The
scene queue trace and screenshot are in the ignored run directory.

At `FUN_00423c50` (RVA `0x23c50`, entry callsite VA `0x421880`), the
depth-sorted list held one type-0/group-0 node at `(8011, 1584, 22798)` with
angles `(57681, 0, 0)`. It referenced a 198-vertex, 318-face model renderer.
The course object candidate had 1,052 vertices, 1,186 faces, and 192 cell
records; the queued mesh's vertex and face pointers did not match the course
tables. The `+0x1ac0c` and `+0x1ac08` list heads were null. The trace therefore
records a moving-race vehicle-like submission in the sampled depth-sorted
list, with no separate scenery entry in the other sampled lists.

For comparison, stationary run `20261106T042920Z-2800230` captured one
depth-sorted node with the same mesh counts at `(6783, 2022, 3963)` and angles
`(0, 0, 0)`. The different pose values across runs are consistent with the
vehicle moving after the Up input; this is a cross-run comparison, not a
within-run pose delta or a native-viewer match. The original capture
`picker-140s.ppm` (SHA-256
`16ae9af82da087a078fb505baaf3bf479fec5465d5db64cdfe79e8e666c68076`) shows
the yellow vehicle at a different Lap 1 road section. A later `screen.png`
(SHA-256
`656ca9906e00d1a9deb50e421524db14815eaf04ee0457bc0572275a719c2c1b`) shows
the volcanic bend, barriers, trees, and roadside sign, but no visible car.
The queue trace is `map-call-entry.log` (SHA-256
`385b5ca9ebd2e1cc6b3da0f6c24d169ae41f7edc29f4dc107d45887ac7171917`); its
GDB continuation is `map-call-gdb.log` (SHA-256
`4b78cf6db7b23728c24f65ab6b9bf92a9d70848c96d17b4fe6e1cc418746410c`).

The process ended with status 124 at its configured 170-second bound after
the queue, texture, resolve, and flip observations; this was not a clean game
exit. The trace adds one moving pose observation and another sampled empty
state for two lists. It does not identify a new object source resource,
connect the pose to the native camera/background, show course scenery in a
scene list, or establish full-scene fidelity. The start gate was narrowed to
the lamp region and now classifies the start transition from green-lamp
pixels alone because red checkerboard and curb pixels elsewhere in the prior
region blocked the earlier green-to-dark gate. The advancing race clock is
still required before input is sent.

## Bounded race camera-callsite sample (2026-11-06)

Run `20261106T055529Z-2824856` used the pinned Asphalt Duell executable
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`;
both post-run checks matched. The isolated Xvfb smoke passed. The replayed
route was the previously verified Liga G stage 1 route (five stages per Liga).
The 115-second capture shows the race grid and the 140-second capture shows
the volcanic road scene; neither capture displays the Liga label.

After the active-race clock gate observed changes `[454, 343]`, the stable
GDB trace installed breakpoint 14 at VA `0x421712` (RVA `0x21712`) in
`FUN_004215c0` (RVA `0x215c0`). This instruction precedes the call to
`FUN_0044bd80` at VA `0x421718`. The breakpoint did not fire before the
second observed generic-scene call at VA `0x421880` to `FUN_00423c50` (RVA
`0x23c50`). The queue sample contained one type-0/group-0 node at
`(6783, 2022, 3963)`, angles `(0, 0, 0)`, with a 198-vertex, 318-face mesh;
the other two sampled list heads were null. This repeats the earlier
no-input pose. The separately scheduled Win32 Up gate timed out without
sending input, so this run is not a movement sample.

This is a bounded no-hit observation for the first tile-render branch only.
`FUN_004215c0` also calls `FUN_0044bd80` at VA `0x42176e`; that branch was
not instrumented here, and the trace does not cover frames before debugger
attachment. It therefore does not show that the tile renderer is absent from
the active race. The runner ended with status 1 after the late key gate timed
out, while GDB detached cleanly. Local-only logs and captures remain under
`analysis/raw/runtime-traces/mcr03/followup/20261106T055529Z-2824856/`:
`map-call-entry.log` SHA-256
`ee622ef9a5247c34f64cfffd5d3ba9c133184b1b0d78df2a8b154b0160e594ef`,
`map-call-gdb.log` SHA-256
`2d499b47ad8f49d198889b5a0f77b0ecb1dbfe1549f70b1c1ec3b87611f696da`,
`picker-115s.ppm` SHA-256
`df8da180792647be161d73c2bd4091447007e5393547809c6d5748822c02867d`, and
`picker-140s.ppm` SHA-256
`f1e872d7b31e8caf68ab657d845e3b3a023063275c00f03dbb2ef420a7c26d0f`.

## Active-race tile-render gate sample (2026-11-06)

Run `20261106T064925Z-2838609` replayed the same verified Liga G stage 1
selection route; each Liga has five stages. It used the pinned executable
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The headless Xvfb smoke passed in run `20261106T064909Z-2838453`; mounted and
repository hashes matched after the bounded game run. No game input was sent.
The active-race clock gate observed changes `[468, 348]`.

At `FUN_004215c0` (RVA `0x215c0`), the pinned x86 instructions call
`FUN_004418c0` at VA `0x4216e9`, test AL at `0x4216ee`, then jump at
`0x4216f0` to `0x421729` when AL is zero. The later `FUN_00441960` call is at
`0x42173f`; its result is tested at `0x421744`, with a zero branch at
`0x421746` to `0x42177f`. The conditional course-tile calls are at VAs
`0x421718` and `0x42176e`, respectively. In the runtime trace, breakpoints at
both test instructions reported `return_al=0`, `loop_count=1`, and
`selected_course_resource_raw=0x1e` (DAT 30). Thus, for the sampled loop,
both `FUN_0044bd80` calls were skipped before generic scene submission at
`0x421880`. Both tile-call-site breakpoints were armed and neither fired
before the two observed generic-scene calls.

The first generic-scene sample again contained one type-0/group-0 node at
`(6783, 2022, 3963)`, angles `(0, 0, 0)`; the other two sampled list heads
were null. The 140-second Xvfb capture still shows the volcanic road,
trackside terrain, car, and race HUD. This run did not inspect the helper
inputs, so the reason for the zero returns was unresolved at this point. A
later trace of the same route is described below.

An earlier no-input trace `20261106T064038Z-2836414` armed both tile-call-site
breakpoints and likewise observed two generic-scene calls without either tile
call marker; it motivated probing the return tests. The latest run ended at
its 150-second bound with status 124, while GDB detached cleanly. Raw evidence
remains local under
`analysis/raw/runtime-traces/mcr03/followup/20261106T064925Z-2838609/`:
`map-call-entry.log` SHA-256
`375b70bdb98048cf6d63229c730c652a4ace72d2ad94d40103357e328d6a4010`,
`map-call-gdb.log` SHA-256
`f7ffbbd60bdc317dc836c998af09bbb42fa08b536634181e1d5a6dd673598ecf`,
`picker-115s.ppm` SHA-256
`f0439e01a013f03dd9d7881f99d6ff70bef40396016610c47585a780fc6b96b2`, and
`screen.png` SHA-256
`3783bfb71d390591141078e03a6b636ed73229318cf223dc0021a6091b1d2757`.

## Active-race tile-helper input trace (2026-11-06)

Run `20261106T071148Z-2843693` repeated the verified Liga G stage 1 route
(five stages per Liga), using the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The isolation smoke passed in run `20261106T071127Z-2843510`; no game input
was sent, the active-race clock gate observed changes `[279, 468]`, and
post-run artifact hashes matched.

At `FUN_004215c0` (RVA `0x215c0`), the trace again sampled raw course resource
`0x1e` (DAT 30), loop count 1, and `return_al=0` at VAs `0x4216ee` and
`0x421744`. This run also broke at each helper entry. At
`FUN_004418c0` (VA `0x4418c0`, RVA `0x418c0`), index 0 had field
`[helper+0x3c8]=0`. The pinned x86 instructions test that value at VA
`0x4418cb` and return AL=0 at `0x4418cf–0x4418d1` when it is zero. At
`FUN_00441960` (VA `0x441960`, RVA `0x41960`), index 0 had
`[helper+0x3b8]=0`; instructions at `0x44196c–0x441973` take the same
zero-return path. The nonzero paths call `FUN_004413a0` at VAs `0x44194a` and
`0x441a23`; neither helper reached that wrapper in this sample. The
`MCR07_DDRAW_LOCK_RESULT` filter for those two wrapper return sites logged no
tile-helper lock result. This explains the observed gate returns for this
sample without attributing them to a DirectDraw Lock failure. The meanings
of the indexed helper fields are established by `FUN_00441740` (VA `0x441740`,
RVA `0x41740`) in the same pinned executable. Its x86 stores at VAs `0x44175b`
and `0x441771` set `+0x3b8` and `+0x3c8` to the two current coordinate
arguments minus their saved values at `+0x3d8` and `+0x3e8`; it then updates
those saved values at `0x441778` and `0x44177f`. The helper clamps these deltas
to the corresponding bounds before the two tile helpers test them. In this
no-input sample, both deltas were zero, so both helpers took their zero-return
paths without requesting a tile redraw. This is an unchanged-coordinate skip,
not a DirectDraw failure. The initial saved-coordinate state and the frame
that first populated this target were not captured.

Both tile-render calls at VAs `0x421718` and `0x42176e` were skipped before
the generic scene call at `0x421880`. Immediately before that call, the trace
copied the full 640×480 RGB565 target at `0x2c70020` with 640-word pitch.
Visual inspection of this pre-generic target shows the race road and bridge,
volcanic terrain, barriers, and gantry already present, without the car. The
generic scene call then queued one type-0/group-0, 198-vertex/318-face mesh at
`(6783, 2022, 3963)` with angles `(0, 0, 0)`; the other two lists were empty.
The later isolated screen capture shows the vehicle and HUD over that scene.
This establishes that the background is present in the target before the
generic object pass in this sampled update. **Inference:** the
unchanged-coordinate skip is consistent with retaining a previously drawn
background. This late debugger attachment does not distinguish that from a
different earlier draw path or reveal the first frame that populated the
target.

A probe in run `20261106T070236Z-2841488` had stopped at the shared lock
wrapper for an unrelated main-view call whose wrapper return address was
`0x441732`. That observation is not a result from either tile helper. The
present run's caller-filtered probe avoids that ambiguity. Its bounded runner
ended with status 124 at 150 seconds, while GDB detached cleanly. Raw evidence
remains local under
`analysis/raw/runtime-traces/mcr03/followup/20261106T071148Z-2843693/`:
`map-call-entry.log` SHA-256
`336115a3401dd35aa467142bcdf1d8e9a549d81d85632cb301dc6c286917caa7`,
`map-call-gdb.log` SHA-256
`3563fe109e856728f0c67814de5e03c0158effe5be44323640ed98171a0dae15`,
`map-call-scene-target-before-generic.rgb565` SHA-256
`a948b2080829de2b77e4b939df1c7d095428e8df2ea0d60fab87e86a127a362d`,
`picker-115s.ppm` SHA-256
`b5e91a4a9c0324caadeba4c199498ebdfe8a891cb7cc6f6a7b9c62832fcd52c6`, and
`screen.png` SHA-256
`14e14f956cd4603b14d801327338ecdcd0c045a9c53fa83e5501da9e080c3a1a`.

## Active-race tile redraw during movement (2026-11-06)

Run `20261106T081422Z-2860383` repeated the verified Liga G stage 1 route
(five stages per Liga) with the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The isolated smoke passed in run `20261106T081401Z-2860208`; post-run hashes
for the repository and mounted EXE/DAT matched. The separate Win32 race-start
gate saw 63 green-lamp pixels, two dark frames and advancing HUD-clock pixels
`(2829, 446)`, then held Up for 10,000 ms. Key-down and key-up both succeeded.
The game-owned course field at this trace was raw resource `0x1e` (DAT 30).

At `FUN_004215c0` (RVA `0x215c0`), the first tile helper call at VA
`0x4216ee` reported index-0 fields `+0x3c8=0xffffff67` and `+0x3b8=0x27f`;
these are signed deltas -153 and 639. The gate returned AL=1 and the call at
`0x421712` entered `FUN_0044bd80` with target `0x2c70020`, pitch 640, clip
`(0,0)..(639,153)`, and camera arguments `(8300,1403)`. Its filtered
DirectDraw Lock result was HRESULT 0 at wrapper return `0x441950`. The second
helper gate at `0x421744` also returned AL=1; its call at `0x421768` used the
same target, pitch, and camera, with clip `(0,153)..(639,459)`. Its Lock
returned HRESULT 0 at wrapper return `0x441a28`. These calls cover the full
640×460 visible map area in two full-width vertical portions. The earlier
no-input run `20261106T080822Z-2858556` observed zero deltas and skipped both
calls. The first call's capture target differs from that no-input target in
281,934 of 294,400 RGB565 words across rows 0–459. This is a cross-run pixel
comparison; the in-run nonzero coordinate deltas, AL returns and successful
Locks are the direct evidence that movement reached the tile redraw path.

Immediately before the generic scene pass at VA `0x421880`, the queue held one
type-0/group-0, 198-vertex/318-face vehicle-like mesh at
`(7473,1786,9028)`, angles `(0,0,0)`; the other two lists were null. This pose
differs from the no-input pose `(6783,2022,3963)` across runs, consistent with
vehicle movement but not a same-run pose delta or native-viewer match. Another
10-second Up run, `20261106T075234Z-2854122`, captured four type-2/group-0
records in list `+0x1ac08`, with renderer fields `3,2,1,0`. Their resources
and visual role are not established; the present run's same list was empty.

The map-call trace completed its capture and GDB detached without the earlier
`finish_step_over` internal assertion. The 115-second `picker-115s.ppm`
(SHA-256 `d2bfec08bf819cc7e3d54e522edc73e13bec7ed9d4bb11b013450ab021a01687`)
shows the active Lap 1 scene after movement. The later 140-second `screen.png`
(SHA-256 `bcf94fb33ea0d0d1b5004f37f29feb5b2397b07fc6ef0e1bea8cdb4a342b2d75`)
shows a Wine Program Error dialog; the bounded runner ended at 155 seconds
with status 124. That later UI capture is not used as a game frame. Raw logs,
target and other captures remain local under
`analysis/raw/runtime-traces/mcr03/followup/20261106T081422Z-2860383/`:
`map-call-entry.log` SHA-256
`0c3c4da7460dbfc1d381344b5a87b6442df8c208009a2b2cc513b64f88c614fb`,
`map-call-gdb.log` SHA-256
`b858b4e55e336673c35ecdfda8c18d8370afecee7dc5b978b8f54278bd53684d`,
and `map-call-scene-target-before-generic.rgb565` SHA-256
`7a296a98ffcbe72f502f7bb1c5b83b13ff7f20b01e50944b23545b2e4d4a3749`.

Reproduce the runner configuration (the click sequence is the verified G1
selector route; run the headless smoke first):

```sh
MCR03_TIMEOUT_SECONDS=155 MCR03_CAPTURE_DELAY_SECONDS=140 MCR03_CAPTURE_SCREEN=1 \
analysis/scripts/run-mcr03-wine.sh \
  --click-after 12 82 110 --click-after 14 82 110 \
  --click-after 22 82 398 --click-after 24 82 398 \
  --click-after 31 530 410 --click-after 33 530 410 \
  --click-after 40 443 449 --click-after 42 443 449 \
  --click-after 53 530 373 --click-after 56 530 373 \
  --click-after 67 438 432 \
  --click-after 71 513 238 --click-after 73 513 238 \
  --click-after 76 580 238 --click-after 77 580 238 \
  --click-after 80 580 238 --click-after 82 580 238 \
  --click-after 84 580 238 --click-after 85 580 238 \
  --click-after 86 580 238 --click-after 87 580 238 \
  --click-after 89 580 238 --click-after 90 580 238 \
  --click-after 91 580 238 --click-after 92 580 238 \
  --click-after 95 443 449 \
  --win32-key-hold-after-race-start 80 30 Up 10000 \
  --trace-map-call-after-active-race 105 15 --capture-at 115 \
  '/run/media/nerver/Asphalt Duell'
```

## Type-2 scene list reaches the projected-polygon rasterizer (2026-11-06)

Run `20261106T123741Z-2892438` used the pinned EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The headless Xvfb/Xauthority smoke and pre/post repository and mounted
EXE/DAT checks passed. The active-race gate observed the green lamps clear and
the HUD clock advance before a 10-second Win32 Up input. The game process later
reached its configured timeout (status 124); GDB detached after the bounded
capture. The isolated 115-second screenshot
`picker-115s.ppm` (SHA-256
`c9a7d3d29a527238c2688b4ec9ee6c79eb94b831a67f7d44fcfa376f330f783a`)
shows the road, bridge, gantry, terrain, cacti and vehicle. The owner field
reported selected DAT resource raw `0x02` for this scene.

At `FUN_00423c50` entry VA `0x421880`, the scene target was `0x2d20020`
with 640-word pitch. The `+0x1ac08` list contained four type-2/group-0
records, in order `(6036,2154,-29595)` / raw `+0x14=3`,
`(6063,2105,23234)` / raw `+0x14=2`, `(6119,1999,-3910)` / raw `+0x14=1`, and
`(6247,1682,-19294)` / raw `+0x14=0`. A breakpoint on the alternate depth-sorted
type-2 call at VA `0x4243c4` did not fire before the captured rasterizer entry.
Together with the pinned callsites below, this sample supports the
`+0x1ac08` rendering route; the individual node that owns the captured polygon
was not read at its callsite.

At `FUN_0043a090` (RVA `0x3a090`) entry, ECX was `0x20d488`; its candidate
scene context matched `0x1ff598`, and the target pointer at context `+0x2800`
was again `0x2d20020`. Pitch was 640 words, height 460, polygon count 8, and
selected-descriptor count 9. The four-vertex polygon was captured along with
the 588,800-byte RGB565 target at entry and at return VA `0x439f2a`. Both
target snapshots have SHA-256
`ab5425db171a34a5e63b58e9dde19fa3c522fe11bbde4e118bdf2d9d4d46e3a4` and
zero changed words. Thus this call made no net pixel change in the captured
target; the cause (for example clipping, degeneracy, or writing existing
colors) is unresolved. The pre-generic target differs from the rasterizer-entry
snapshot in 963 words over x=286–372, y=215–240, but those changes cannot be
assigned to this polygon. Raw captures and logs remain local under
`analysis/raw/runtime-traces/mcr03/followup/20261106T123741Z-2892438/`.

The pinned EXE disassembly supplies the static path: `FUN_00423c50` reads the
`+0x1ac08` head at VA `0x424093`, calls `FUN_00424c70` at `0x4240ad`, then
calls `FUN_00439c90` at `0x4240eb` and conditionally `FUN_00439eb0` at
`0x4240f6`. `FUN_00439eb0` calls `FUN_0043a090` at VA `0x439f25`
(instruction bytes `e8 66 01 00 00`); its next instruction is the captured
return site `0x439f2a`. In `FUN_0043a090`, VA `0x43a260` loads the output
pointer from context `+0x2800`, and VA `0x43a66c` stores a 16-bit word through
the span pointer (`66 89 01`). The same-run pointer equality connects that
software rasterizer's output to the main scene target. It does not identify
the object's resource, material, or visual role, and does not connect the
course face table at `+0x3850/+0x3854` to this path.

The vertex trace has also been narrowed to the fields actually used for screen
coordinates. In `FUN_00439f40`, VAs `0x439ff3` and `0x43a001` arithmetic-shift
the fixed-point values at vertex offsets `+0x18` and `+0x1c` by 16. A short
field at `+0x24`, printed by the initial probe, is not established as a screen
coordinate and is excluded from interpretation.

Reproduce the bounded trace (the specialized GDB helper is enabled by
`MCR07_SCENE_OBJECT_TRACE=1`):

```sh
MCR07_SCENE_OBJECT_TRACE=1 \
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive \
  --map-call-entry-drive-after-second 120
```

In run `20261106T123741Z-2892438`, the sampled polygon caused no net target-word
change. The follow-up below records a changed word from a later polygon in a
different run. The course face table remains a separate collision/query
representation until a draw consumer is demonstrated.

## Type-2 scene node reaches a changed RGB565 store (2026-11-06)

Run `20261106T153326Z-2975014` used the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The isolated Xvfb/Xauthority smoke passed, and pre/post checks matched both
repository and read-only mounted EXE/DAT files. The race-start gate observed
74 green-lamp pixels, two dark frames, and an advancing HUD clock before a
10-second Win32 Up input. The owner candidate reported raw course resource
`0x02`; this trace does not independently map it to a Liga or stage. The
bounded Wine process ended at its configured deadline (status 124) after GDB
detached; this is not a clean-exit claim.

At generic-scene callsite VA `0x421880` in `FUN_004215c0`, the scene context
was `0x1ff598`, the owner candidate was `0x1f715c`, and the scene target was
`0x2c70020` with 640-word pitch. The pinned `FUN_00423c50` path loads list
`+0x1ac08` at VA `0x424093` and conditionally calls `FUN_00439eb0` at VA
`0x4240f6`. At that callsite, the captured list head was node `0x207ed0`:
type 2/group 0, coordinates `(6026,2154,-29590)`, `field_0=0x22b694`, and
`next=0x207eb4`. The list contained four nodes. Runtime category-2 array
`0x207e7c` also had count four; this matches the pinned `FUN_00424610` setup,
which reads the category-2 array/count from the scene subobject and prepends
eligible nodes to `+0x1ac08` (array stride `0x1c`). These pointers are
run-specific.

The list-render path reached `FUN_0043a090` with raster context `0x20d488`;
its scene-context candidate matched `0x1ff598`, and its output pointer matched
the main scene target `0x2c70020`. The captured metadata reported 640-word
pitch, 460 visible rows, seven polygons, and eight selected descriptors. The
pinned wrapper calls `FUN_0043a090` at VA `0x439f25` (bytes `e8 66 01 00 00`),
with return site `0x439f2a`; its object-render return was captured at
`0x439f3b` for node `0x207ed0`.

The first changed target-word store in this object call was on polygon loop
index 1, polygon pointer `0x20d514` (four vertices). At rasterizer store VA
`0x43a66c` (bytes `66 89 01`), address `0x2cb6782` mapped to pixel `(305,225)`
using the captured target base and 640-word pitch. The before artifact contains
RGB565 word `0x93ec`; the two-byte after artifact contains `0xc52b`. The next
instruction is VA `0x43a66f`. This directly attributes one changed word in the
main scene target to the sampled type-2 object-render path. Later static/runtime
analysis resolves the node's `field_0` to slot 3 of the race-owner runtime
table; it is not a direct DAT pointer. The underlying asset/material dependency,
visible subject, and any relation to the course face table remain unknown, and
this is not a full target-image comparison.

The original GDB expression yielded `0xffffc52b` for the 16-bit register value
and marked the equality flag false because it was compared without a 16-bit
mask. The raw two-byte after-store artifact independently reads
`0xc52b`. The helper has since masked the register value and comparison to 16
bits, and its parser requires a matching post-store word. Two follow-up runs
passed isolation preflight but did not reach a successful post-fix trace: run
`20261106T154049Z-2979380` hit the bounded 30-second GDB attach timeout, and
run `20261106T154544Z-2983370` failed the later advancing-clock gate. Neither
changes the captured before/after memory evidence; neither verifies the revised
logger end to end.

## Type-2 node resolves to a runtime owner-table slot (2026-11-06)

This narrows the source pointer for the node sampled above. Static instruction
observations are bound to the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

At `FUN_0041fbf0` (RVA `0x1fbf0`), VA `0x41fc21` computes the table base as
`owner+0x3405c`; VA `0x41fc2e` calls `FUN_00412f50` after passing `0x78`, the
race entity count, and `4`. It then passes the same table to `FUN_00407ca0`
for each entity. `FUN_00412f50` initializes 80 records with `0x13c`-byte
stride. At `FUN_004201b0` (RVA `0x201b0`), VA `0x42040e` calls
`FUN_00411390` in the per-entity update path; VA `0x420612` reloads
`owner+0x3405c`, and VA `0x420618` calls `FUN_00413220` on that table.

The x86 in `FUN_00420e80` (RVA `0x20e80`) builds the type-2 source array from
active runtime records: VA `0x420efd` (`8d 97 84 41 03 00`) points EDX at
`owner+0x34184`, VA `0x420f08` (`8a 42 0c`) checks the record's active byte,
and VA `0x420f32` computes an array slot in the scene subobject at `+0x88e4`.
The stores at `0x420f3d` (`89 68 14`) and `0x420f40` (`89 10`) write the
record index to node `+0x14` and the record pointer to node `+0`. VA `0x420f4e`
advances the record pointer by `0x13c`; VA `0x420f54` bounds the loop at 80
slots. `FUN_00424610` then routes eligible type-2 records to `+0x1ac08`.

This matches the same-run capture: owner `0x1f715c` gives table base
`0x22b1b8`; the queue head's `field_0=0x22b694` equals
`owner+0x34184+3*0x13c`, and its `renderer_field=3` is the same slot index.
`FUN_00424c70` (RVA `0x24c70`) passes that index through `FUN_00413320` to
populate the descriptor-pointer array at its `+0xe6ac` context. The captured
list-render callsite at VA `0x4240f6` calls `FUN_00439eb0`; that wrapper calls
`FUN_0043a090` at VA `0x439f25`, leading to the changed store already recorded
above. This links the sampled word to a dynamic owner-table slot, rather than
to a direct course-face pointer.

The table's exact subject remains unknown. The static path shows initialization
with race entities and updates from their processing routines, which supports
calling it a car-associated runtime object pool; it does not prove whether a
rendered entry is a vehicle part, a trail/effect, or another dynamic object.
The canonical DAT read summary for this run reports a full read of resource 2
and reads from vehicle-range resources, but its file-offset events do not map
those bytes to this runtime table. An exact search of all 104 vehicle model
payloads and course resource 2 found no selected 24-byte descriptor record or
its first 12 bytes. This excludes direct copies of those byte sequences only;
it does not rule out transformed or separately referenced data.

This trace therefore does not identify static road, terrain, or scenery
geometry. The next scene-object investigation should target another renderer
category or the course background itself, and should preserve the five-stage
per-Liga track mapping already established for Liga A through Liga G.

The successful trace's ignored artifacts remain under
`analysis/raw/runtime-traces/mcr03/followup/20261106T153326Z-2975014/`.
`map-call-entry.log` SHA-256 is
`8e6656bfaa4fe3d5ec4c1eaa64b146a20baa373d947f33415609198e9910675b`.
The 80-byte changed-polygon capture SHA-256 is
`542a901a4aca0e57ffc078198e7af83939b31ab7aa0016b23f4f02ae66645ccd`;
the before and after two-byte word captures have SHA-256
`1eba2f88d5b64740165d8e54df22edadbfae8adc46740e78c7140242c1dd41fd` and
`dc55b207597c0e2d26d929949db882e96460ba39c188ff66b6d86ee6c02e617b`,
respectively. These files remain local and ignored.

Reproduce the successful pinned, isolated trace with:

```sh
MCR07_SCENE_OBJECT_TRACE=1 \
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next \
  --advance-race-start --drive-forward --drive-input-method win32-scancode \
  --trace-map-call-entry-during-drive \
  --map-call-entry-drive-after-second 120 --schedule-delay-seconds 20
```

Static callsite and instruction observations are bound to the pinned EXE hash
above. They establish the route and the 16-bit store instruction; the runtime
trace supplies the same-run queue-node, polygon, target, and word linkage. The
resource/material source and full-scene visual meaning remain open.


## Five scene categories and a Liga A stage-3 background sample (2026-11-06)

The runtime sample is bound to the pinned Asphalt Duell executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. The
isolated headless smoke passed before launch; repository and mounted
executable and DAT hashes matched after the run. The command selected the
established second-next race choice, raw course resource `2`. The five-stage
mapping in the [track inventory](MCR-07-TRACK-INVENTORY.md) identifies this as
Liga A, stage 3. No driving input was sent.

**Observed at runtime:** run `20261106T164821Z-3005578` stopped at the first
generic-scene call, VA `0x421880` in `FUN_004215c0`. The course object was
`0x1fb61c` with 452 vertices and 542 faces. The 640-word-pitch target
`0x2c70020` was dumped immediately before generic scene submission (614,400
bytes). Its RGB565 rendering shows desert ground, a diagonal road, bridge,
start gantry, and cacti.

At this same scene call, depth-sorted list `+0x1ac04` had one type-0/group-0
node at `0x1fffec`, with renderer `0x20bbeac` and coordinates
`(4282,2229,-20581)`. The captured renderer has 198 vertices and 318 faces.
The unflagged list `+0x1ac0c` and type-2 list `+0x1ac08` were null. Thus this
snapshot contains no queued type-1, type-2, type-3, or type-4 nodes. The
single type-0 mesh is consistent with the previously identified selected-car
mesh. This is one scene-call snapshot, not a census of every frame or track.

Both course-tile update gates in this run returned `AL=0` before the
conditional `FUN_0044bd80` calls. The target already contained the environment
when the generic scene pass began, but may retain pixels drawn on a previous
frame. The screenshot does not prove when each background pixel was written
or that `FUN_0044bd80` alone supplies every visible environmental element.

**Static x86 path:** the same pinned executable is analyzed with Ghidra
12.1.2. `FUN_004215c0` (RVA `0x215c0`) calls `FUN_00420e80` at VA `0x4215de`,
then `FUN_00423a20` at `0x4215ef`, and the generic renderer at `0x421880`. In
`FUN_00420e80` (RVA `0x20e80`), VAs `0x420e8e–0x420ea6` clear the five
scene-array counts at offsets `+0xdedc` through `+0xdeec`; VAs `0x420ee0`,
`0x420eeb`, and `0x420ef6` call `FUN_004106e0`, `FUN_00411e10`, and
`FUN_0040fb10`. It separately builds type 2 from the 80-slot runtime table,
as documented above.

The other producers write multiple arrays whose semantic roles are not yet
established. `FUN_004106e0` (RVA `0x106e0`) populates type-0 records at scene
offset `+0xa54` with `0x2c`-byte stride from a separate object-manager
argument. `FUN_00411e10` (RVA `0x11e10`) populates type 0, 1, 3, and 4 arrays
at offsets `+0xa54`, `+0x1b84`, `+0x91a4`, and `+0xd024`, based on per-record
subtype fields. `FUN_0040fb10` (RVA `0xfb10`) traverses 64 linked-list heads
and emits types 0 and 1. `FUN_00407a70` (RVA `0x7a70`), called separately
from `FUN_00420e80`, also emits type-1 records. These data flows explain why
the queue snapshot is a bounded observation; the source identity and
course-scene role of these other inputs remain open.

`FUN_00423a20` (RVA `0x23a20`) projects the five arrays before calling
`FUN_00424610`. Its x86 at VA `0x423a31` uses the type-0 array at `+0xa54`;
`0x423a60` uses type 1 at `+0x1b84`; `0x423a9c` uses type 2 at `+0x88e4`;
`0x423ad9` uses type 3 at `+0x91a4`; and `0x423bb5` uses type 4 at `+0xd024`.
`FUN_00424610` then routes eligible type-2 records to `+0x1ac08`, other
unflagged records to `+0x1ac0c`, and depth-sorts flagged records into
`+0x1ac04`. The run's complete queue snapshot therefore found one type-0
mesh and no additional generic-scene submissions at that call.

**Inference and limit:** the observed environment pixels precede the generic
object queues, while the queue contains only the selected-car-compatible
mesh. Combined with earlier call-order traces, this supports prioritizing the
course/background raster and its captured camera/window state when explaining
the missing stage-3 road and scenery in the viewer. It does not prove that
these pixels came from course DAT resource 2 directly, identify individual
scenery assets, or establish camera-aligned visual parity. The native
candidate-2 default capture is a separate partial raster at camera
`(5143,1925)` and remains qualitative.

The bounded Wine process ended at its configured deadline with status 124
after the debugger detached; the capture itself passed. Local ignored artifacts
are under
`analysis/raw/runtime-traces/mcr03/followup/20261106T164821Z-3005578/`.
The map-call log SHA-256 is
`eaa7379bee49a375fdc31cbd79b3312c826f2d05ecb976732209ae4e10347cae`; the
pre-generic target SHA-256 is
`7f4311919dbde6089c9fe6136310052ce6d249267d98b4af19550e2141da2d0c`; and the
isolated screen capture SHA-256 is
`ba175bea7cb4aee07be32c471ae844f58e215b0d895e87ef58e11a51afebc1dd`.
The native candidate-2 capture SHA-256 is
`17d05f02f241cbc6dc2e1d2458c8389b46e686535dc8ad465440bcc6132bace5`.

Ghidra evidence IDs for this analysis:
- `FUN_004215c0` pseudocode `ev_8f0b6da565075284bc1ca1424657e2921e608da73f97ac9f438b5d88b9a82994`; x86 `ev_2e34fed33de669c8ef63b885b52e28b5e11c9fe237e18776465bdfe3c6282d6d`.
- `FUN_00420e80` pseudocode `ev_bf3f83e0b3dc1bfa48ebd2d03040dca5ed69069b2232182cd4c1c0607dcae75b`; x86 `ev_ebce9964963b46b2590f90cbd2cd00cd8f317636b8b83c0a5e6b0be9980e4a84`.
- `FUN_004106e0` pseudocode `ev_1302fd51d5c07ffc7e25c3f72c4a8dda5f752ef9b377be5a2b333f35429c3bab`; x86 `ev_904b6938f82ce5b74166980e44bc56b436feccab898bec1896385bb6e0a9f99f`.
- `FUN_00411e10` pseudocode `ev_4f8a8c28b0cbd2bfa9bac309c584b6ba8e13be2f6d7b6e393592ec1ac87fbd03`; x86 `ev_5091730351c3ad0eceeeb1c52a0433aae01dbc8a56804ba2e04e6979d72ef17a`.
- `FUN_0040fb10` pseudocode `ev_a4072db02292321a61764a2db9c9eabc212bf8c5fc9a8c22339eef30fb43b194`; x86 `ev_d45822882d41df19f2925e86cc8129d12cf023cd9d3e33d4233d937e2624ba1a`.
- `FUN_00407a70` pseudocode `ev_c516e59183c3e4563d0302cc36ef30159db840644b5f5102d0da73d2f4c27e32`; x86 `ev_c399d6f24057b73b55def945ea1f926cdda69799429b45f9f17b2052028b2494`.
- `FUN_00423a20` pseudocode `ev_2db3b37ff74ac5adb645a84a2d5d30d2c907327f452f5b6cb37f222a58a280ae`; x86 `ev_aa3d385194488022dd409d79e7e1a706e32ed935823e622ff50a7f83decc40a8`.
- `FUN_00424610` pseudocode `ev_3ce1e5becafa0197b020ddad26df3c2fc31e6e69917340eff564e05d712818f6`; x86 `ev_05cae9b839772e18baf48efe3ee01349af109392cc6b67c0941784471e1e74fa`.

This preserves the explicit five-stage-per-Liga mapping: Liga A stages 1–5
are resources 0–4, and this sample is stage 3/resource 2.

## Camera-aligned Liga A stage-3 background comparison (2026-11-06)

The pinned isolated smoke passed in run `20261106T171847Z-3011605`. The
following bounded race trace, `20261106T171906Z-3011821`, selected raw course
resource `2` (`second-next`), which is Liga A stage 3 under the five-stage
mapping. The selected-car row was 2. The runtime probe exited successfully;
the Wine process reached its configured deadline with status 124 after all
captures. Post-run repository and mounted EXE/DAT hashes still match the
canonical values above.

The start gate observed 74 green-lamp pixels, two dark frames, and an
advancing race clock. It then sent one 10-second Up hold through the isolated
Wine `SendInput` helper (`0x48` extended scan code; key-down and key-up both
succeeded). At the ensuing frame path, `FUN_004215c0` (RVA `0x215c0`) took
both tile-update branches: the gates at VAs `0x4216ee` and `0x421744` returned
`AL=1`. Both DirectDraw Locks succeeded with HRESULT 0.

The first `FUN_0044bd80` call at VA `0x421718` used target `0x2d20020`, pitch
640 words, clip `(0,458)..(639,459)`, and camera `(5914,1463)`. The second call
at VA `0x42176e` used the same target, pitch, and camera with clip
`(636,0)..(639,458)`. These are bottom-edge and right-edge incremental redraws,
not full-screen redraws. At the same `FUN_004215c0` iteration, the target was
captured before generic scene submission at VA `0x421880`; its 640×480 RGB565
dump is 614,400 bytes. The generic queues held one vehicle-compatible type-0
mesh and four type-2 runtime objects; the unflagged queue was empty. Those
type-2 objects' visual meanings remain unresolved.

The native viewer now accepts `--raster-camera X Y`; this passes the original
course-raster pixel coordinates to the same portable tile-map compositor and
preserves them on reset and candidate switching. Rendering resource 2 at
`(5914,1463)` produced a 640×460 RGB565 background. Compared with the first
460 rows of the captured original target, `294350/294400` pixels match exactly
(`99.9830%`); 50 RGB565 words differ. This is a background-only comparison at
one observed camera state. It does not compare the car, HUD, or dynamic scene
objects, and the 50 differences are not yet classified.

The original race viewport capture is
`analysis/raw/mcr03/followup/20261106T171906Z-3011821/screen.png`; its isolated
game-viewport crop used in PR #10 has SHA-256
`f17227cc70444ebf38c6e0cbcd7909f01f47b166a13538d363cf24d1010ede7a`. The
cropped native viewer screenshot at the same raster camera is
`analysis/raw/mcr07/evidence/liga-a-stage-3-camera-5914-1463/native-viewer.png`
with SHA-256
`8e0f55037305878d353a3b64ea80fe61da081f483e63f5db1152be4fd43bd8e9`.
The original pre-generic target's visible 640×460 PNG has SHA-256
`a0ee0b1277afb0f4db9db54858e7dc8d7eff692d27fd68b823fb7166a4caad54`; the
portable compositor output at `(5914,1463)` has SHA-256
`7ff405a427ac17260d84bf6bafadb4d17a7a04c57709688dbd68b9adfc841734`.
Their source RGB565 hashes are `8b5c6d3195f79e207d077ed8f462a48579ab38d0606e37c5ae6e62c3eb07e7c8`
and `3ded27f0f368db2db9810691cf96d1ecc32379eec10f8ae54283d220ffaa631e`,
respectively. These generated images and raw captures remain ignored and
local; the PR uses GitHub CLI media attachments.

Reproduce the direct comparison with the canonical local DAT:

```sh
build/dev/mcr_course_tile_map_renderer_tests --compare-target \
  extracted/asphalt-duell/datfile.dat 2 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T171906Z-3011821/map-call-scene-target-before-generic.rgb565 \
  5914 1463 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T171906Z-3011821/liga-a-stage3-native-5914-1463.ppm
```

The log `map-call-entry.log` SHA-256 is
`b9c67d311c146a53c244058328c99901e0aa47cfc31ad037dda1fa83d71c1d34`; the
GDB trace `map-call-gdb.log` SHA-256 is
`016521bf21ac3133fbdadaacc37e2be4fc07c4b165c585f156426de27bfe7e54`. The
isolated gameplay screenshot SHA-256 is
`9776b43d3706686e9debe3eae2e021e39720b974cd276d768eff1ae6a3778ea5`.

## Camera-aligned Liga A stage-2 background comparison (2026-11-06)

The headless isolation smoke passed in run `20261106T181718Z-3027002`. Bounded
runtime trace `20261106T181734Z-3027156` used the pinned executable and DAT,
entered the race for the second Liga A choice, and observed raw course resource
1 at owner field `+0x414b0`. Per owner confirmation, five stages make this
Liga A stage 2. Post-run repository and mounted EXE/DAT hashes matched the
canonical identities recorded above.

At `FUN_004215c0` (RVA `0x215c0`), the call at VA `0x421718` entered
`FUN_0044bd80` (RVA `0x4bd80`) for resource 1. The target was `0x2d20020`, with
640-word pitch, full-screen clip `(0,0)..(639,459)`, and raster camera
`(5751,2261)`. Before generic scene submission at VA `0x421880`, the debugger
captured the 640×460 RGB565 course target, a tile pattern, 512 decoded samples,
768 working-color bytes, both lookup tables, and the 256-pixel tile output.
The trace reported `MCR07_ENVIRONMENT_TRACE_CAPTURE=passed`. The bounded Wine
process then ended at its configured timeout with status 124 after capture and
cleanup; this is not reported as a clean game exit.

The native compositor matches 293,397/294,400 visible RGB565 pixels (99.659%)
at the captured resource and camera. The 1,003 differing pixels remain
unclassified. The comparison contains only the course background before
generic scene submission; it excludes the car, HUD, and dynamic scene objects.
The original target SHA-256 is
`a2d2cedf5fb5684013233321d4fbbbafb4122c22db3dfb116b7e25bd49bc6c36`; the
native PPM SHA-256 is
`fb84a8d4d5f3e864ed73304d345b27f945036af30db8647bc2fac5805a23e8a0`; and the
comparison panel SHA-256 is
`10e287908106e8c52c1e08ce2ea50ead213e20e4373256b01f60f87e0dff00c2`.
Runtime and debugger logs have SHA-256 values
`d03c198eba3fd054d63b0e4077a3d4a04df850a0abcab89de9ee42922a2a339f` and
`775e7d85dab91dde912d46856a24707c03e04530df83c7ff875cb62c100cfd68`,
respectively. The captures remain ignored and local; the comparison panel is
attached to Draft PR #10 with GitHub CLI.

Reproduce the native comparison with the canonical local DAT and captured
RGB565 target:

```sh
build/dev/mcr_course_tile_map_renderer_tests --compare-target \
  extracted/asphalt-duell/datfile.dat 1 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/mcr07-course-render-target.rgb565 \
  5751 2261 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/liga-a-stage2-native-5751-2261.ppm
```

The isolated route and environment-trace options are reproducible from the
matching run recipe in the [MCR-07 track inventory](MCR-07-TRACK-INVENTORY.md#liga-a-stage-2-camera-aligned-background-comparison-2026-11-06).

## Native heightfield course-tile surface (2026-11-07)

**Observed in the native viewer:** Liga A stage 1/resource 0 decodes to a
64×64 height grid with world half-extent 15. Its tile-map overview contains
27,540 cells in a 324×85 rectangle starting at source column 212, row 81;
23,211 cells reference decoded tiles, 768 are empty references, and 3,561
are unpopulated. The viewer decodes the full 16×16 RGB565 pixels of each
referenced tile into a 5,184×1,360 texture and draws that texture over a
centered, aspect-preserving area of the heightfield with `T`. Empty and
unpopulated cells use the same magenta and gray markers as the 2D overview.
The free-camera reset maps the center of the selected 640×460 raster viewport
through the same centered, aspect-preserving projection used by the tile
surface. Resources 0-2 use their observed raster-camera positions; resources
3-34 use their tile-coverage navigation starts. The camera then uses a fixed
navigation heading and pitch. This makes reset track-specific but does not
recover an original 3D camera state.
On resources 1 and 2, the corresponding full-resolution textures are
4,960×2,528 and 5,488×1,664. The captured resource-0 view also showed its
270 indexed course faces as a loop-shaped orange surface with `M` enabled.
That is a diagnostic draw of the existing face records, not evidence of their
original material or road draw path.

**Observed in native startup captures:** the initial 16M-pixel cap forced
average-color fallback on 14 of 35 maps. The overview builder now downsamples
each RGB565 tile to 8, 4, 2, or 1 pixel per side when 16×16 would exceed that
bound. Empty and unpopulated markers survive downsampling. After this change,
a hash-checked Xvfb/Mesa sweep rendered one frame and uploaded a source-tile
texture for all 35 confirmed Liga A-G resources. Resource 0 uploaded
5,184×1,360 at 16 pixels per tile; resource 14 uploaded 3,616×1,384 at 8
pixels per tile. These results establish native loading and texture upload,
not an original 3D transform or rendering match. A local resource-14 capture
is `analysis/raw/mcr07/pr-evidence/native-course-surface-liga-c5-8px.png`.

**Inference, limited to the preview:** the source tile-map rectangle is mapped
to a centered area of the heightfield while preserving its aspect ratio. The
map origin and dimensions do not establish a shared coordinate system or the
original terrain/material transform. The orange face mesh does not align with
this projected tile texture, so the face mesh starts disabled. The exact
blocker is the missing verified transform between tile-map row/column
coordinates and heightfield world X/Y coordinates. Recovering that transform
and validating it against the resource-0 face mesh is the smallest next
implementation step before adding static scenery objects.

## Native source-grid map and interactive camera (2026-11-07)

**Observed in the native viewer:** resource 0's tile-map plane uses the source
324×85 row/column grid directly, with one world unit per cell and the decoded
5,184×1,360 RGB565 texture at 16 pixels per cell. Its initial free-camera pose
maps the observed A1 raster camera `(5143,1925)` to source-grid position
`(-32.562,-11.188)` and altitude `24.898`. The camera is top-down. This is a
coordinate mapping into the source map for navigation; the relationship to the
64×64 heightfield and original 3D world remains unknown.

**Observed in isolated Xvfb/Mesa interaction:** with the viewer opened on
resource 0 using `--free-camera`, a 1.5-second held `D` moved the camera across
the map. Pressing `V` linked the raster view to camera `(5287,1925)`, 144
pixels (9 map cells) to the right of the initial raster camera. Pressing `R`
restored `(5143,1925)`. The start and moved views are
`analysis/raw/mcr07/pr-evidence/native-map-grid-a1-start.png` (SHA-256
`cc30cb223079c17993acabfbd275ef31d8f7e9ee7d92342d1130eab72c0e6670`) and
`analysis/raw/mcr07/pr-evidence/native-map-grid-a1-pan.png` (SHA-256
`384a5e88012132dae4f6fb975f6017e74860cb97ee1b94bda45bd83070cfe41e`). They
show the same Liga A stage 1 resource at two camera positions, not two stages.
The X11 key helper now flushes a held press before its wait so the application
receives the intended hold interval.

This validates visible native map navigation and raster-view linkage only. It
does not establish terrain elevation, alignment with the course faces, original
camera behavior, or a complete 3D race scene. The next visual milestone still
requires a source-supported tile-to-heightfield transform and a traceable
static scenery resource, transform, and draw/material path.

## Native heightfield preview navigation and raster return (2026-11-07)

**Implementation:** the `--free-camera` mode now opens the decoded 64×64
heightfield with the source tile texture mapped through the existing
centered, aspect-preserving projection. The projection and resulting camera
pose remain inferred; this does not establish the original course transform.
`--source-grid` preserves the directly navigable source-cell plane. `H`
switches between the source-grid plane and heightfield preview. Free-camera
movement now maps back to a raster camera through the inverse of the same
inferred projection. A regression check in
`tests/formats/course_payload_test.cpp` round-trips a non-zero source-map origin and
rejects non-finite positions.

With the source texture on, terrain outside the projected map footprint uses a
slate-blue diagnostic color instead of the heightfield elevation ramp. Within
the projected footprint, empty pattern references remain magenta,
unpopulated cells remain gray, and black RGB565 pixels remain valid decoded
tile output. Turning `T` off explicitly returns the elevation-color diagnostic.
This prevents the textured preview from presenting terrain beyond the map as
decoded scenery.

**Observed in native Xvfb/Mesa:** after verifying the pinned DAT SHA-256, a
held `D` for 350 ms moved the resource-0 camera from the reset pose derived
from raster camera `(5143,1925)`. The two 1280×800 heightfield frames differ at
113,088 pixels. Pressing `V` opened the corresponding tile-raster location at
`(5143,1539)`, where 1,189/1,189 visible cells had references, with zero
unpopulated cells, empty references, or uncovered black pixels; 342 black
pixels were produced by valid tile output. Pressing `R` restored the original
heightfield view byte-for-byte at the screenshot level. Pressing period
switched the same viewer to Liga A stage 2/resource 1 and reset to observed
raster camera `(5751,2261)`; its raster had 1,230/1,230 referenced cells and
zero uncovered black pixels. Separate headless captures of free-camera resets
for resources 0, 1, and 2 all loaded their own heightfield and texture.

The interactive images remain under ignored `analysis/raw/mcr07/`:

- `final-environment-a1-start.png`, SHA-256
  `c714d62b664a0cbd71a62be3290f60a796ea96714ec87d8c768d8dfd18d3dd5c`.
- `final-environment-a1-pan.png`, SHA-256
  `a0aa670f248e419ef55d86be1d7df418539f9261b0bdd6686be6c56b7da15e73`.
- `final-environment-a1-linked-raster.png`, SHA-256
  `d5090b6c039c9fef8c8b262206222d7ba859085d03916f08d7d25c4b3febdbda`.
- `switch-a1-to-a2-after2s.png`, SHA-256
  `a7a34b3e7a09a66ce9c00870e891ff1f64a6d1e36af846c6a8f3388ab7b1017c`.

This demonstrates native movement, reset, track switching, and the inverse
navigation link only. No original-game frame was captured at the moved raster
camera `(5143,1539)`, so no image-parity claim is made there. The original
camera-aligned A1/A2/A3 background comparisons above remain the only
native-versus-original comparisons in this viewer. The actual map-to-world
transform, static scenery source/material path, and complete race scene remain
open.

## Inferred face-to-raster course preview (2026-11-07)

**Implementation:** the native viewer now fits an affine mapping between the
indexed course-face XY surface and low-saturation gray road pixels in the
decoded tile-map texture. It rasterizes the face records, searches candidate
affine projections, and keeps the fit only when road-mask F1 is at least 0.30.
The viewer applies the accepted transform to the heightfield texture UVs and
uses its inverse for free-camera reset and raster return. Lower-scoring or
missing data retains the earlier centered, aspect-preserving fallback. This is
a visual registration based on two DAT-derived sources; it does not establish
the original game's UV transform or prove that the face table is used by its
road draw path.

**Observed in native Xvfb/Mesa captures:** resource 0/A1 fit F1 0.731,
resource 2/A3 0.775, and resource 34/G5 0.527. The A1 reset uses observed
raster camera `(5143,1925)` and maps its viewport center to heightfield world
`(-2.775,0.326)` at altitude 8.0. A second explicit camera pose shows the
bridge and left loop from a different section. G5 uses its DAT-derived
tile-coverage start. The native preview displays decoded road surfaces,
bridges, water, and terrain; it remains a textured heightfield preview rather
than a reconstructed static-object scene.

An Xvfb/Mesa one-frame sweep rendered all 35 verified A-G resources to the
native renderer. The fit passed F1 0.30 on 26 resources; 9 used the centered
fallback: 13, 15, 17, 21, 23, 25, 26, 31, and 32. All 35 exited successfully
after producing a 1280×800 frame. This checks broad loading and rendering; the
nine fallback results are not face-alignment claims. The sweep command was:

```sh
xvfb-run -a env LIBGL_ALWAYS_SOFTWARE=1 bash -c \
  'set -e; for resource in {0..34}; do \
    build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
      --track "$resource" --free-camera --capture /dev/null; \
  done'
```

The A1 full-map overview has 23,211 referenced cells, 768 empty references,
and 3,561 unpopulated cells. Those absent cells keep their magenta/gray source
markers. Outside the mapped texture the renderer uses its slate-blue
diagnostic color. At the observed A1 raster camera, all 1,230 visible tile
cells are referenced; 1,355 black pixels come from valid tile output and zero
black pixels are uncovered. The camera-aligned original/native background
comparison remains 293,081/294,400 exact RGB565 pixels for A1 at `(5143,1925)`;
this compares the raster background only, not the full native preview against
the original 3D race scene.

The evidence images are kept under the ignored local path
`analysis/raw/mcr07/pr-evidence/`:

- `native-course-a1-navigation-affine.png` combines the reset A1 view and a
  shifted view of its bridge/loop; SHA-256
  `3e0000ed2baf1f0411af37c3f25a4933fd5a224aa323bdd13a40497da1bbc125`.
- `native-course-g5-stage5-affine.png` shows the additional Liga G stage 5
  preview; SHA-256
  `268cfb608bf49e7775a03a2787fc69cd01c31beb9f129b7930415b497a3f7bc1`.

The A-G comparison gallery remains 35 distinct stage panels, five per Liga;
these are supplemental native-view evidence, not additional stage entries.

**Validation:**

```sh
cmake --build --preset dev --target mcr_track_viewer mcr_course_payload_tests
build/dev/mcr_course_payload_tests
```

The payload test covers affine UV placement, inverse camera/raster round-trip,
and synthetic face-to-road registration. Native captures of A1, A3, and G5
loaded the fitted projection. The original/native comparison and black-pixel
classification above remain bounded to their observed raster camera; the
original engine transform, static scenery draw/material path, and full-scene
parity remain unresolved.

## Inferred DAT course-face texture overlay (2026-11-07)

**Implementation:** the indexed course-face triangles now appear over the
heightfield by default; `M` toggles them and `--no-mesh` starts with them
hidden. When the road-mask fit passes F1 0.30 and the
decoded source texture was uploaded, the native renderer samples the tile map
at each face vertex using that same inferred face-to-road projection. On a
low-confidence track, `M` keeps the orange diagnostic mesh; the centered
fallback is not used to assign face UVs. This exposes the existing DAT face
geometry as a textured native surface, but the fit remains inferred. It does
not establish that the original renderer draws this face table or uses these
UVs or materials.

**Observed on A1/resource 0:** the F1 0.731 fit placed all 810 triangle
vertices inside the decoded 5,184×1,360 source texture. A captured 1280×800
frame with `--mesh` differs from the heightfield-only frame at 249,894 pixels
(24.4%), confirming that the face overlay contributes visible output. The
native frame is
`analysis/raw/mcr07/pr-evidence/native-course-a1-face-texture.png`, SHA-256
`36d9aed17a75d5672cad4fbf97537b616bf35bd55f541e72ecb22260f7cc55a0`. Its
caption identifies it as an inferred native visualization, not an original
game capture.

**Default startup check (2026-11-07):** On the hash-pinned local DAT, two
1280×800 A1 frames under Xvfb/Mesa—default and `--no-mesh`—differ at 178,888
of 1,024,000 pixels. The changed pixels lie in the lower course region and
include the road and bridge, confirming visible face-surface output at startup.
This is a native rendering check, not a match with the original draw path. The
temporary comparison frames were written under `/tmp`, not added to the repo.

```sh
env LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  SDL_VIDEODRIVER=x11 xvfb-run -a \
  -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
    --track 0 --capture /tmp/mcr07-default-a1.ppm
env LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  SDL_VIDEODRIVER=x11 xvfb-run -a \
  -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
    --track 0 --no-mesh --capture /tmp/mcr07-no-mesh-a1.ppm
```

**Validation:** the focused course-payload test checks projected face UVs and
that the centered fallback leaves face textures disabled. The native renderer
smoke draws a two-triangle textured DAT-face surface and verifies all four
RGB565 texture quadrants. An Xvfb/Mesa one-frame `--mesh` sweep rendered all 35
A-G resources: 26 used fitted face textures and the nine low-confidence
resources kept diagnostic faces. A1 uses the fitted face texture; the overlay
does not change the existing raster comparison or black-region classification.
This earlier sweep used only the original narrow road mask. The sweep command
was:

```sh
xvfb-run -a -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  env LIBGL_ALWAYS_SOFTWARE=1 bash -c 'set -e; for resource in {0..34}; do \
    build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
      --track "$resource" --free-camera --mesh --capture /dev/null; \
  done'
```

## Broader inferred face-to-road masks (2026-11-07)

**Implementation:** the affine fitter retains its original mask first
(maximum RGB chroma 7, luminance 60–130), then tries medium (12, 45–145) and
broad (20, 35–165) near-neutral RGB565 masks. It accepts the first result with
F1 at least 0.30, preserving existing narrow-mask fits and keeping the
centered fallback when all three fail. The broader masks do not change the
claim boundary: this is a visual registration heuristic, not the recovered
engine UV transform.

**Observed:** all nine resources below, which used the centered fallback in the
earlier narrow-mask sweep, now produced accepted fits in native Xvfb/Mesa
rendering. Each log reports a completed 1280×800 frame. `Textured / total`
counts the DAT face vertices whose inferred UVs lie inside the source tile
texture.

| Resource | Liga stage | Fit F1 | Textured / total face vertices |
| ---: | --- | ---: | ---: |
| 13 | C4 | 0.397 | 692 / 786 |
| 15 | D1 | 0.448 | 1,408 / 1,716 |
| 17 | D3 | 0.370 | 996 / 1,452 |
| 21 | E2 | 0.447 | 1,941 / 2,952 |
| 23 | E4 | 0.407 | 2,425 / 2,886 |
| 25 | F1 | 0.488 | 1,611 / 2,010 |
| 26 | F2 | 0.490 | 1,567 / 1,704 |
| 31 | G2 | 0.465 | 2,287 / 2,646 |
| 32 | G3 | 0.502 | 1,593 / 1,722 |

Serial 1280×800 native captures show the new textured surface on C4/resource
13 and D1/resource 15:

- `analysis/raw/mcr07/pr-evidence/native-course-liga-c-stage4-multiprofile.png`,
  SHA-256 `cdb3ac58a96f0bfc51ae70ef8eb289d92a6ff074b1fe73663c20d1cee9d81148`.
- `analysis/raw/mcr07/pr-evidence/native-course-liga-d-stage1-multiprofile.png`,
  SHA-256 `3e95a1778aff8d9a58854d03360cb1189523280c4c0cd2005cbdfc94c024850c`.

The two serial capture commands exited successfully. Some of the other parallel
Xvfb wrappers emitted a process-cleanup warning after their render logs had
already recorded the completed frame and fit; their graphics results were
reviewed from those logs.

The first mask still returns the existing A1/resource 0 and G5/resource 34
fits at F1 0.731 and 0.527. Combined with the prior 26-resource sweep and the
nine newly accepted resources, all 35 A-G stages now have an accepted inferred
registration. This does not establish the original camera or static scene
object/material path.

**Coarse-search optimization (2026-11-07):** coarse registration hypotheses
now sample every fourth road-mask block rather than every second; refinement
continues to score the full road mask. On A1, one headless native low-view
launch completed in 7.73 s versus 11.34 s at the previous spacing, with the
same F1 0.731 and byte-identical 1280x800 output (SHA-256
`6bd44a5360f3d90e4c84b1b96f134323af5ce636f3b3584fa053b736ca5632b7`). A
no-image Xvfb/Mesa sweep of resources 0-34 completed all frames with accepted
fits; F1 ranged from 0.375 to 0.826. The sweep saved no screenshots.

## A1 generic scene-array snapshot (2026-11-07)

The bounded isolated run `20261107T202932Z-3354340` selected the initial
course route (DAT resource 0/A1). The pre-run smoke passed, the active-race
clock gate passed, and repository/mounted EXE and DAT hashes matched the
canonical identities above. No driving input was sent. The process ended at
the configured deadline after the GDB snapshot detached (status 124).

**Observed at VA `0x421880`**, after `FUN_00423a20` projected the five
scene arrays and immediately before `FUN_00423c50`:

| Array | Count | Record stride |
| --- | ---: | ---: |
| Type 0 | 1 | `0x2c` |
| Type 1 | 0 | `0x1c` |
| Type 2 | 0 | `0x1c` |
| Type 3 | 0 | `0x28` |
| Type 4 | 0 | `0x1c` |

The sole type-0 record's renderer pointer at record offset `+0x14` is
`0x020bbeac`. The same run's renderer probe identifies that pointer as the
selected vehicle mesh with 198 vertices and 318 faces. Thus this sampled A1
generic scene boundary contains no additional static scenery renderer. This
does not prove that every frame or track uses the same queues, or exclude a
separate path.

**Implementation consequence:** the original-looking background is already
represented by the DAT tile raster path, so it is now the launch view. `V`
switches to the inferred 3D heightfield/face view. The
remaining 3D fidelity blocker is the unrecovered mapping from tile-raster
coordinates to course-world geometry and the original camera projection, not
an identified static object waiting to be loaded.

The exact scene counts and bounded record bytes remain local and ignored:

- `analysis/raw/runtime-traces/mcr03/followup/20261107T202932Z-3354340/map-call-entry.log`
  SHA-256 `43d65ba0d0f172f291b498f265f03028f5c1889a46340553e3b21f618e8e9faa`.
- `analysis/raw/runtime-traces/mcr03/followup/20261107T202932Z-3354340/mcr07-scene-array-type0.bin`
  SHA-256 `c9b09acd7796e0cce3c07bf98970db4a50cbad55cc76a5c41b221e4c0731f85e`.

The Ghidra pseudocode dossier for `FUN_00423a20` is Evidence
`ev_9d603bc4d31f60cc74ddd7b9591e117ec0f4b8789465cef02ee740d59da9956a`,
bound to the pinned EXE SHA-256 above. Its array bases and strides are static
observations; the counts and sole vehicle renderer are the separate runtime
observation.

## Prefix destination correction (2026-11-10)

**Observed:** In the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00406da0` (RVA `0x6da0`) advances `ecx` by twice the masked prefix
word at VA `0x406ea1`. This destination is cumulative, including when the
signed word skips the write at `0x406ea4`. The earlier cross-check below
missed this accumulation.

**Validation:** With cumulative destinations, the existing course-0 capture
`20261105T042318Z-2116696`, camera `(5143,1925)`, matches all
294,400/294,400 RGB565 background pixels, versus 293,081 before the fix.
The existing comparison command below now expects the full match. Replaying
resource 1 at `(5751,2261)` and resource 2 at `(5914,1463)` against the
original targets using the commands below also gives 294,400/294,400 each.
These are background states, not full-scene or 3D parity. Earlier comparison
counts in this historical evidence note describe the pre-fix implementation.

## Bilinear terrain preview (2026-11-08)

**Observed:** the hash-pinned AsphaltDuell.exe (SHA-256
75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af)
scales two coordinates against the stored height grid in FUN_0044cf80
(RVA 0x4cf80). VAs 0x44cf9c-0x44cfbe compute the coordinate scales from the
half extent at object +0x3f4c; calls at 0x44cfc6 and 0x44cfd3 convert them
through FUN_00451f30 (RVA 0x51f30). VAs 0x44d00c-0x44d058 read adjacent
rows and columns from +0x384c and combine them with the two fractional
coordinates. The helper uses FISTP with round-toward-zero control at VAs
0x451f3b-0x451f4c.

**Implementation:** the native preview now evaluates the bilinear surface at
four subdivisions per axis inside each stored height cell. Its source height
samples remain unchanged; resource 0 renders a 253×253 terrain grid (127,008
triangles). This makes rendered ground-follow and texture coverage edges
smoother without populating areas outside mapped tile data. The subdivision
is a viewer rendering choice; no original terrain draw or tessellation path
has been established.

**Validation:** the non-symmetric 2×2 saddle fixture checks bilinear center
and off-center samples (0.4375 and 0.484375), plus generated subdivision
indices. Native 1280×800 Xvfb/Mesa captures of Liga A stage 1 and Liga G
stage 5 render successfully; each reports 64×64 source samples, 64,009
terrain vertices, and 127,008 triangles. These are native viewer checks, not
matches with original 3D rendering.

## 3D missing-tile coverage mask (2026-11-07)

**Implementation:** the native renderer now receives the decoded map's
per-cell coverage beside its RGB565 tile texture. A nearest-filtered `R8` mask
is sampled on the textured heightfield and inferred course-face surfaces, so
empty or unpopulated cells use the slate-blue no-data color instead of their
magenta/gray diagnostic placeholders. Raster, source-grid and mini-map views
retain the diagnostic markers; the mask does not add scenery.

**Observed:** an Xvfb/Mesa native A1/resource-0 capture rendered at 1280×800
with the existing inferred face-road fit (F1 0.731). The log reports a
324×85 map with 23,211 referenced, 768 empty-reference and 3,561 unpopulated
cells. The visible 3D course no longer paints the missing-cell placeholders
over the road/terrain; the mini-map still shows them. The captures are local
and ignored:

- `analysis/raw/mcr07/coverage-mask-a1-survey.png`, SHA-256
  `c0bee813f4d9c049cec3c7f28b2efa9249717e3977fb75a630dc7025d093cfc5`.
- `analysis/raw/mcr07/coverage-mask-a1-source-grid.png`, SHA-256
  `3ea63e02ee76d9dbf9e2d4d6512bd8200335bbb1f035457ddf5e6202442e5540`.

**Validation:** `cmake --build --preset dev --target mcr_track_viewer`,
`python3 analysis/scripts/check_docs.py`, and both one-frame native capture
commands completed successfully. The source-grid capture retains the
diagnostic map markers. This is a rendering improvement only; the fitted
tile-to-world mapping and original 3D transform remain inferred.
