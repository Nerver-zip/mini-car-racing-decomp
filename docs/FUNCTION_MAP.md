---
title: "Function Reconstruction Map"
summary: "Lightweight table of original Asphalt Duell functions that existing evidence has already investigated, with RVA, recovered role, C++ counterpart, implementation status and fidelity status. Consult it before analyzing or reimplementing a function; update it when a milestone changes a row."
category: tracking
status: current
tags:
  - functions
  - reconstruction
  - fidelity
---

# Function reconstruction map

This map is an index, not an inventory of the executable. It lists only
functions that existing evidence in this repository already investigated.
Absence from the table means "not investigated", not "not important". Ghidra's
function list is not a complete accounting of the game's behavior.

**Reference binary:** `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, image base
`0x400000`. RVA = virtual address − `0x400000`. Names are Ghidra defaults
(`FUN_<address>`); no semantic names are invented. Do not reuse a row for any
other binary hash.

## Status vocabulary

Implementation status and fidelity status are tracked separately. An
implemented function is not thereby behaviorally equivalent.

| Implementation status | Meaning |
| --- | --- |
| `IDENTIFIED` | Address and rough role seen in evidence; behavior not worked out. |
| `ANALYZED` | Behavior (partly) documented in an evidence report; no C++ counterpart. |
| `PARTIALLY_IMPLEMENTED` | C++ reproduces some documented behavior; the rest is listed under limitations. |
| `IMPLEMENTED` | C++ reproduces all documented behavior of the routine. |
| `UNRESOLVED` | Role or semantics are open questions. |

| Fidelity status | Meaning |
| --- | --- |
| `NONE` | No comparison against the original beyond reading the disassembly, reading a file layout, or passing tests. |
| `BEHAVIOR_VERIFIED` | Outputs compared with traced or captured original values for the stated cases only (see [COMPARISON.md](COMPARISON.md) level 3 or higher). |

A pipeline or unit test passing is not `BEHAVIOR_VERIFIED`. Use the scope
column to say which cases were compared.

## Investigated functions

Evidence codes used in the last column. Search the cited document for the
`FUN_` name for the detailed trace.

| Code | Evidence document |
| --- | --- |
| `A` | [MCR-06 vehicle appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md) |
| `H` | [MCR-06 handoff](MCR-06-HANDOFF.md) |
| `P` | [mesh payload specification](../formats/ASPHALT-DUELL-MESH-PAYLOAD.md) |
| `V` | [visibility specification](../formats/ASPHALT-DUELL-VISIBILITY-MAP.md) |
| `M5` | [MCR-05 renderer evidence](../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md) |
| `T` | [MCR-07 course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md) |
| `TI` | [MCR-07 selector candidate inventory](../analysis/evidence/MCR-07-TRACK-INVENTORY.md) |
| `DR` | [datfile reader evidence](../analysis/evidence/DATFILE-READER.md) |
| `DF` | [datfile format specification](../formats/DATFILE.md) |
| `R139` | [resource 139 evidence](../analysis/evidence/RESOURCE-139.md) |
| `RC` | [prioritized resource consumers](../analysis/evidence/RESOURCE-CONSUMERS.md) |
| `C2` | [MCR-02 structured resource map](../analysis/evidence/MCR-02-STRUCTURED-RESOURCE-MAP.md) |
| `C3` | [MCR-03 record lineage](../analysis/evidence/MCR-03-RECORD-LINEAGE.md) |
| `C4` | [MCR-04 semantic resource reconstruction](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md) |
| `RS` | [variable-step record chain specification](../formats/ASPHALT-DUELL-RECORD-CHAIN.md) |
| `VM` | [vehicle resource map specification](../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md) |

### Archive and resources (MCR-01 to MCR-03)

| Function (RVA) | Recovered responsibility | Impl. status | C++ counterpart | Fidelity | Known limitations | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| `FUN_0042c5f0` (`0x2c5f0`) | Opens `datfile.dat` read-only and loads the 425 little-endian offset/length pairs (3,400 bytes) of the resource index. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/datfile_index.hpp`, `src/formats/datfile_index.cpp` (`tests/datfile_index_test.cpp`) | `NONE` | Only the table decode and bounds checks are reproduced. No file opening, seeking or Win32 I/O. Short-read and malformed-file behavior is unverified. | DR, DF, C3 |
| `FUN_0042c800` / `FUN_0042c870` (`0x2c800`, `0x2c870`) | Selects a resource by numeric ID (sets current length and position from the index) and performs bounded reads that reject reads past the active entry. | `ANALYZED` | none | `NONE` | Pseudocode shows no index-range check in `FUN_0042c800`; not reproduced as a reader. | DR, DF, C2 |
| `FUN_0041ac40` (`0x1ac40`) | Loads a mode-specific resource bundle through `FUN_0041eca0` and dispatches it: modes 1, 5 and 6 to `FUN_00421f10`, mode 3 to `FUN_00422290`, modes 7–9 to `FUN_004229f0`. | `ANALYZED` | none | `NONE` | Allocation ownership above the caller buffer is unresolved; mode semantics are not established. | C2, C3 |
| `FUN_0043ab10` (`0x3ab10`) | Priority-A structured loader for IDs 198–252: reads each archive entry into a staging area (bounded reads via `FUN_0042c870`). Applies `FUN_0043f710` to IDs 218–225 and to one of two mutually exclusive ten-ID sets (233–242 or 243–252, chosen by a global flag), and `FUN_0043fd70` to IDs 228–232. | `ANALYZED` | none | `NONE` | Track or vehicle meaning of IDs 218–252 is not established (inference only). | C2, C3, RC |
| `FUN_0043f710` (`0x3f710`) | Rebases a 16-bit-counted pointer table: adds the resource base to each 32-bit entry, writes table start and end pointers, and packs the two 16-bit header fields at `+8`. | `ANALYZED` | none | `NONE` | Reading the entries as resource-relative offsets is inferred from the base addition and call sites. The original performs no bounds check. | C2, C3, RC |
| `FUN_0043fd70` (`0x3fd70`) | Rebuilds the slot table of a variable-step record chain: stores the runtime address of each record in `count` slots at `+0x08` and advances by each record's `+0x0c` step value. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_record_chain.hpp`, `src/formats/asphalt_duell_record_chain.cpp` (`tests/record_chain_test.cpp`, `tests/record_chain_asset_test.cpp`) | `NONE` | The C++ decoder validates the chain and keeps slot words opaque; it never writes pointers and is deliberately stricter than the original. Pointer rebasing is not reproduced. | RS, C2 |
| `FUN_004481f0` (`0x481f0`) | Priority-B state loader: reads fixed IDs 124 and 120–123, then table-selected groups (158–166, 167–171, 175–178, 172–174, 179–181, 182–189). Applies `FUN_0043fd70` to 158–178 and 180, and loads audio IDs 194–195 through `FUN_00442d00`. | `ANALYZED` | none | `NONE` | The role of the loaded state is unknown; menu or setup assets are plausible but not shown. The vtable call at `0x448218` has an unused return value. | C2, RC |
| `FUN_00421f10` (`0x21f10`) | Consumer of mode 1, 5 and 6 bundles. Copies the bundle count to object state and walks 108-byte records (MCR-03). Stores each input record's `+0x364` value at object `+0x414b0` before the visibility loader. MCR-04 also reads it as a per-player loop (3,000-byte stride) that passes record fields `+0x0c`/`+0x10` to `FUN_00407ce0`. | `ANALYZED` | none | `NONE` | The two documented loop readings (108-byte bundle records and 3,000-byte player records) are not reconciled in one trace. | C2, C3, C4, VM |
| `FUN_0041fce0` (`0x1fce0`) | Per-entry transform of loaded records (sine/cosine, then `FUN_0043bc50`) and per-driver geometry setup: reads each record's parser-slot index (`+0x7ec`), fetches the object from the resource-slot table and calls `FUN_00417950`, `FUN_00408110` and `FUN_0040c100`. | `ANALYZED` | none | `NONE` | Only the observed call flow is documented. The transform formulas and derived geometry fields are not reproduced. | C2, C3, C4, VM |
| `FUN_00450040` (`0x50040`) | Resource-139 consumer: selects ID 139 (8,757 bytes), reads it, sets up a 640×480 DirectDraw surface, passes its channel masks to `FUN_0043e6f0` and calls the parser `FUN_0043f2b0` with one record. | `ANALYZED` | none | `NONE` | The role of resource 139 is unknown (an image-like color payload is a candidate). Static evidence only, not a runtime trace. | DR, DF, R139, RC |
| `FUN_0043f2b0` (`0x3f2b0`) | Parses resource 139: six header words, 16 groups of 32 rows, a byte count per row and 3-byte records. Converts the 16-bit value at record offset `+1` through `FUN_0043eb60` and writes it back. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_resource139.hpp`, `src/formats/asphalt_duell_resource139.cpp` (`tests/resource139_test.cpp`) | `NONE` | The C++ decoder checks the layout and keeps the 16-bit value raw (`source_rgb565`). The `FUN_0043eb60` color conversion and the write-back are not reproduced. The meaning of the count byte and of the record's first byte is unknown. | R139, DR, DF |

### Vehicle resources (MCR-04)

| Function (RVA) | Recovered responsibility | Impl. status | C++ counterpart | Fidelity | Known limitations | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| `FUN_0044ee10` (`0x4ee10`) | Model/variant resource lookup. Indexes the 8 × 13 table (IDs at `DAT_0046c9c4`, variant offsets at `DAT_0046c990`). Variant `-1` returns the row's first resource; other variants index within the row. | `IMPLEMENTED` | `include/mcr/formats/asphalt_duell_vehicle_resource_map.hpp`, `src/formats/asphalt_duell_vehicle_resource_map.cpp` (`tests/vehicle_resource_map_test.cpp`) | `BEHAVIOR_VERIFIED` for variant 8 of the eight picker rows only (IDs 274, 287, 261, 300, 313, 352, 326, 339). Those IDs match the renderer buffers and the isolated picker DAT read trace in MCR-06. The variant argument is inferred from that trace, and the `-1` default path is not compared. | The original has no visible bounds check; the C++ rejects out-of-range inputs as an explicit policy. | C4, VM, A |
| `FUN_00407ce0` (`0x7ce0`) | Per-driver model record. Reads the 28-byte static record for the model index through `FUN_0044edf0`, resolves the resource ID with `FUN_0044ee10` and stores it at driver record `+0xb00`. A per-model float from `FUN_0044ee80` goes to `+0xb04`. | `ANALYZED` | none (the lookup itself is `FUN_0044ee10`) | `NONE` | The meaning of the `+0xb04` float is unknown. The 28-byte record is not decoded. | C3, C4, VM |
| `FUN_0041dd00` (`0x1dd00`) / `FUN_00424f20` (`0x24f20`) | Per-driver resource load. `FUN_0041dd00` copies each driver's resource ID (3,000-byte stride), selects the DAT extent and calls `FUN_00424f20`, which allocates the next parser slot, calls `FUN_00417ae0` and returns the slot index stored at driver `+0x7ec`. | `ANALYZED` | none | `NONE` | The bytes are passed through, not decoded here. The native allocation model is not reproduced. | C4, VM, A |

### Vehicle rendering (MCR-05/06)

| Function (RVA) | Recovered responsibility | Impl. status | C++ counterpart | Fidelity | Known limitations | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| `FUN_00417ae0` (`0x17ae0`) | Loads vertices, 32-byte face records, palettes, indexed textures and per-face group bytes from a mode resource. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_mesh_payload.hpp`, `src/formats/asphalt_duell_mesh_payload.cpp`, `src/render/vehicle_mesh.cpp` | `BEHAVIOR_VERIFIED` for source vertex XYZ in the started-race samples (rows 0–7, after row-specific translation) and for the indexed texture buffers of the picker samples (rows 0–7, variant 8) | The parser is structural, not a complete decoder. The picker allocation's source-XYZ prefix does not match DAT (lifecycle discrepancy, open). The 104-resource pipeline passes are not comparisons. | P, H, A, M5 |
| `FUN_004142e0` (`0x142e0`) | Textured edge/span walker with packed U/V stepping and a per-texel indexed address expression. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_scanline.hpp`, `src/render/native_scanline.cpp`, `src/render/vehicle_mesh.cpp` (address rule) | `NONE` against full original frames | Lighting, quad coverage and final pixels are not compared. The address rule uses U/256 and V/64 texel units; exact native span rounding is unverified. | A, H |
| `FUN_00413df0` (`0x13df0`) | Visible-face dispatch. A zero prepared color word takes the textured path (`FUN_004142e0`); a nonzero word takes the flat-color path (`FUN_004148e0`). | `PARTIALLY_IMPLEMENTED` | `src/render/vehicle_mesh.cpp` (signed-selector rule), `src/render/native_renderer.cpp` (flat-color draw) | `NONE` | Flat-color values depend on face levels that the viewer derives from an inferred light direction (see `FUN_00413e40`). | A |
| `FUN_00413e40` (`0x13e40`) | Per-face preparation before dispatch. Copies the signed selector and backface flag, derives the face level (5–31) from transformed normals and packs the flat color word from the quantized source channels. | `PARTIALLY_IMPLEMENTED` | `src/render/vehicle_mesh.cpp` (selector handling) | `NONE` | The original face-level computation from transformed normals is not reproduced; the viewer uses an inferred light direction. Only the selector semantics documented in evidence are reproduced. | A |
| `FUN_004153d0` (`0x153d0`) | Builds the 32-level palette ramp: each source channel byte is multiplied by `level + 5`, divided by 36, reduced to its DirectDraw width and shifted into its mask. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/material_diagnostic.hpp`, `src/render/material_diagnostic.cpp` (`expand_native_intensity_ramp`; `tests/vehicle_render_data_test.cpp`) | `NONE` | The arithmetic and width/shift packing follow the evidence. The shared packing helper also maps an all-zero result to the lowest bit of each channel; no evidence records that for the ramp, so the zero case is unverified. No runtime ramp table was compared, and the native table storage is not modelled. | H, A, M5 |
| `FUN_00414d00` (`0x14d00`) | Resolve of the picker and mode-1 sample buffers: the 2×2 averaging resolve for the picker and the one-axis packed-pair branch for mode 1 (object field `+0x174`). | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/material_diagnostic.hpp` (`resolve_native_2x_rgb16`, `resolve_native_2x1_rgb16`) | `BEHAVIOR_VERIFIED` for the mode-1 horizontal branch only, in the single observed RGB565 display mode: 9,381 of 12,570 fully covered pixels exact and the rest within one RGB channel level across eight near-time race pairs. The 2×2 picker branch is `NONE`. | Other display formats are unverified. The samples are not frame-locked. | A, H |
| `FUN_00440fd0` (`0x40fd0`) | Extracts the DirectDraw RGB mask shifts and widths at runtime. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/material_diagnostic.hpp` (`NativePixelFormat`, consumer side only) | `NONE` | The masks `f800/07e0/001f` from one Wine 640×480×16 run are the input to this routine, not its extracted shifts. The viewer takes masks as supplied and does not query DirectDraw. | A, DF |
| `FUN_00413a60` (`0x13a60`) | Fixed-point projection of source vertices. Each vertex is transformed by the signed 8.8 coefficient rows into a 16.16 X and Z and a signed 16-bit Y delta, and the projected origin and bounds are computed. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_projection.hpp`, `src/render/native_projection.cpp` | `NONE` against full frames | Only the mode-2 body and wheel-group-zero portion is reproduced. The flag-0 initial-matrix branch and other groups are not reproduced. Runtime picker offsets are unknown. | A |
| `FUN_004156c0` (`0x156c0`) | Mode-2 viewport placement and clipping. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_projection.hpp` | `NONE` | The viewer supplies centered offsets, not captured runtime values. | A |
| `FUN_00416470` (`0x16470`) | Builds per-part matrices. Group zero's `+0x204` matrix is converted through `FUN_004255d0`; wheel axle offsets and reflection are applied; steering (`+0x284`) and spin (`+0x288`) are applied per wheel group. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/orbit_camera.hpp`, `src/render/vehicle_mesh.cpp` | `NONE` | Steering and spin field values were not sampled live, so nonzero-angle wheel projection is unverified. The picker preview angle (child `+0x1824`) was sampled in later runs; it feeds the dynamic Z matrix, which is a separate input. | A |
| `FUN_004255d0` (`0x255d0`) | Converts float matrix coefficients to signed 8.8 (×256, +0.5, truncate toward zero via `FUN_00451f30`). | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/orbit_camera.hpp`, `src/render/orbit_camera.cpp` (`native_picker_coefficient_to_8_8`) | `NONE` | Supported by the instruction trace and regression tests only. The picker coefficient inputs are viewer-chosen. | A |
| `FUN_00415d20` (`0x15d20`) / `FUN_00415ec0` (`0x15ec0`) | Mode-1 wheel generation (64 vertices, 52 faces) and cap UV writing over the 64×16 descriptor. | `PARTIALLY_IMPLEMENTED` | `src/render/vehicle_mesh.cpp`, `src/render/pinned_wheel_texture.cpp` | `BEHAVIOR_VERIFIED` for the 64 generated wheel vertices and their group markers, within one coordinate unit, in the started-race samples for rows 0–7. Cap UVs and the 52-face topology are `NONE`. | Live wheel angles, dynamic wheel animation and exact raster parity are open. | A, H |
| `FUN_0044c0c0` (`0x4c0c0`) | Expands the course visibility grid into row runs. | `PARTIALLY_IMPLEMENTED` | `include/mcr/render/native_visibility_runs.hpp`, `src/render/native_visibility_runs.cpp` (`tests/vehicle_render_data_test.cpp`) | `BEHAVIOR_VERIFIED` for sampled race-start calls on the three tested courses: the pointer-contiguous captured rows replay exactly against the selected grids (DAT 2 with row 0 / Micro, 26 and 32 rows, and with row 3; DAT 0 and DAT 1 with row 3, 32 rows each). Later discontinuous pointers were excluded; not all predicted rows were captured. | Native code-1 and suppression semantics are unknown. The viewer does not apply the mask (`NOT_APPLIED`). | V, A, H |
| `FUN_00423c50` (`0x23c50`) | Type-0 scene submission. For each type-0 object in the unflagged (`+0x1ac0c`) and depth-sorted (`+0x1ac04`) queues, converts the angle bytes at `+0x1e`/`+0x1f` to radians (×0.0245436914265) into `+0x284`/`+0x288`, then calls `FUN_00413700` and `FUN_004137a0`. | `ANALYZED` | none | `NONE` | Not implemented. Live steering and spin values were not sampled. | A |
| `FUN_00424a70` (`0x24a70`) | Reads the per-face component-group byte (object `+0x4c`) for groups 1–9 and builds component subsets. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_mesh_payload.hpp` (`component_group_id`), `include/mcr/render/vehicle_mesh.hpp` (per-face field) | `NONE` | Subset and component-object construction (base-handle table, `FUN_004237c0` objects) is not reproduced. Group names and wheel binding are unresolved. The viewer reports the byte as metadata. | A |
| `FUN_0041dd00` (`0x1dd00`) | Course-resource initialization path; calls `FUN_0044c6f0` at VA `0x41e689` with object `+0x44c0` and the selected resource buffer. | `ANALYZED` | none | `NONE` | Static call relationship only; the native viewer reads the local DAT directly and does not reproduce original allocation or initialization side effects. | T |
| `FUN_0044ed60` (`0x4ed60`) | Selector-table getter. Reads 12-byte triples from the ordinary table at VA `0x46cbb8` for rows 0–7, or from VA `0x46cf78` for row `-1`; the first dword yields the candidate resource ID. | `ANALYZED` | none | `NONE` | Static table analysis finds 40 distinct ordinary IDs and 10 row-`-1` candidates. The mapping to displayed labels, input procedures, and the complete UI track count is unresolved. The other two table dwords are opaque. | T, TI |
| `FUN_0044c6f0` (`0x4c6f0`) | Loads course data and constructs an object with row bounds/pointers, a height grid, geometry metadata, vertices, 28-byte face records, and renderer tables. The owner `+0x414b0` selected IDs 0, 1, and 2 in three existing race traces. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_course.hpp`, `src/formats/asphalt_duell_course.cpp`, optional `tests/course_payload_asset_test.cpp` | `NONE` | C++ parses the height/triangle prefix only. It does not reproduce allocations, precomputed tables, visibility structures, in-memory face-record writes, course map rows, palette state, tile-pattern loader state, or loader side effects. | T, V, A |
| `FUN_0044cf80` (`0x4cf80`) | Scales two coordinates using object fields `+0x3f4c` (half extent) and `+0x3848` (height-grid dimension), converts through `FUN_00451f30`, and bilinearly samples the height array at `+0x384c`. | `ANALYZED` | `height_sample` decodes one stored sample; `prepare_track_world_mesh` uses the sample spacing implied by the transform. | `NONE` | The C++ does not reproduce bilinear interpolation, `FUN_00451f30`, bounds behavior, or original axis semantics. | T |
| `FUN_0044c640` (`0x4c640`) | Spatial face-grid query: adds the half extent, divides the first two coordinates by cell size, bounds against the grid dimension, and looks up face-cell data. | `ANALYZED` | none | `NONE` | The viewer renders all decoded faces and does not reproduce this lookup or its rounding behavior. | T |
| `FUN_0044d300` (`0x4d300`) | Prepares a 64×64 face-cell lookup by calling `FUN_0044c640` for a regular set of positions; called by `FUN_004229f0`. | `ANALYZED` | none | `NONE` | Lookup construction and allocation are not reproduced. Its exact downstream role is not assigned beyond face lookup. | T |
| `FUN_0044c4c0` (`0x4c4c0`) | Queries course face geometry on the per-frame vehicle-update path; its result is passed to `FUN_0040a0a0` and `FUN_00409650`. | `ANALYZED` | none | `NONE` | The spatial consumer is connected to an active update path, but collision, grounding, or other gameplay semantics are unresolved. The viewer does not call it. | T |
| `FUN_004215c0` (`0x215c0`) | Frame scene path. Calls the course background renderer at VA `0x421718` or `0x42176e`, then calls the generic scene path at VA `0x421880`. | `ANALYZED` | none | `NONE` | The disassembly shows both course-raster call sites before generic submission; the course-0 runtime trace observed the first. Other frame states and render passes are not reconstructed. | T |
| `FUN_0044bd80` (`0x4bd80`) | Resolves visible course map rows/cells and draws full or clipped tile patterns through `FUN_00406f10` and `FUN_00406f50`. | `ANALYZED` | none | `NONE` | Dynamic tracing confirms a 640×460 RGB565 course background. The row/cell map interpretation, camera transform, palette generation, and full native port remain open. | T |
| `FUN_00406f10` / `FUN_00406f50` (`0x6f10`, `0x6f50`) | Full and clipped tile wrappers. Both decode a pattern and prepare working colors before invoking their respective tile draw helpers. | `ANALYZED` | none | `NONE` | Calls are traced to course map patterns. Helper memory layout and the final pixel algorithm are not reproduced in C++. | T |
| `FUN_00406fa0` (`0x6fa0`) | Initializes tile helper storage, sets the pattern group count to 24, and builds/reuses lookup state. | `ANALYZED` | none | `NONE` | Static instructions identify setup fields. Allocation, reuse, and all lookup initialization behavior are not ported. | T |
| `FUN_00406b20` (`0x6b20`) | Decodes a pattern prefix and 24 groups: signed 10-bit seed, 4-bit run count, then signed residual values selected by a 2-bit prefix. | `PARTIALLY_IMPLEMENTED` | `include/mcr/formats/asphalt_duell_tile_pattern.hpp`, `src/formats/asphalt_duell_tile_pattern.cpp` (`tests/course_tile_pattern_test.cpp`) | `BEHAVIOR_VERIFIED` for the first 256 decoded words of one course-0 runtime pattern in run `20261105T020040Z-2022641` | The portable decoder validates framing and output values but does not recreate original helper storage or palette/render side effects. The runtime comparison covered one pattern and a 512-byte original output prefix. | T |
| `FUN_00406da0` (`0x6da0`) | Expands decoded groups through lookup tables into an intermediate working-color buffer and applies optional pattern remapping. | `ANALYZED` | none | `NONE` | The trace captured one 768-byte working buffer and its 131,072-byte lookup table; color semantics and portable arithmetic are not reconstructed. | T |
| `FUN_004073c0` (`0x73c0`) | Draws a full course tile into the RGB565 target using helper buffers and lookup state. | `ANALYZED` | none | `NONE` | Target pixels were captured for one tile, but the helper's complete input/output mapping is not yet implemented or compared. | T |
| `FUN_00407610` (`0x7610`) | Draws a clipped course tile through the same helper and lookup state. | `ANALYZED` | none | `NONE` | One clipped call was observed. Clip-bound and edge behavior are not reconstructed. | T |

## How to update

- Add or change a row in the same PR that adds the evidence or code. One row
  per function (or tightly coupled pair); do not paste traces here.
- Link the evidence document and, where possible, the test that exercises the
  C++ counterpart. Name the exact cases compared when marking
  `BEHAVIOR_VERIFIED`.
- Record unimplemented portions of a routine under *Known limitations*; a
  half-reconstructed function is `PARTIALLY_IMPLEMENTED`.
- Never promote a row on the strength of Ghidra pseudocode alone. Follow the
  rules in [WORKFLOW.md](WORKFLOW.md#low-level-reconstruction-rules).
- Do not add coverage percentages.
