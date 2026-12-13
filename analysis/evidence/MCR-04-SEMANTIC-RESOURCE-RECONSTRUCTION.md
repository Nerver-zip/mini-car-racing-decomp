---
title: "MCR-04 Vehicle Model Resource Reconstruction"
summary: "Evidence behind the model/variant to resource mapping and the vehicle mesh payload structure parsed by FUN_00417ae0."
category: evidence
status: current
tags:
  - vehicles
  - resources
  - mcr-04
---

# Evidence: MCR-04 vehicle-model resource reconstruction

- Investigation date: 2026-11-01
- Exact game edition: Asphalt Duell
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Image base: `0x400000`
- Tool: REA 6.8.0 / Ghidra 12.1.2
- Classification: binary layout and parser checks observed; resource role inferred or unknown as noted

## Question

Can the repeated archive-resource group be tied to the game's per-driver
model selection, native loader, in-memory payload, and an independently
reproducible menu observation?

## REA/Ghidra status

REA listed the open Ghidra Program as `target-75df2508c80c.exe` for the pinned
PE32 x86 executable. `list_documents` returned the executable SHA-256 and
Ghidra 12.1.2 (`ev_fb34e00071871faae0334569083f14266558e1a76928b4bcb8da28bce82ef94a`).
A fresh `analyze_function` request for `FUN_00417ae0` returned its RVA,
pseudocode/assembly availability, CFG and value-flow coverage
(`ev_23e38b8d70ded4d5c093c03962ec0c8998a21d33465e90ed4fddb20adeed0a16`,
parent dossier `ev_e2d3756c21c4be70d065ced0f63d5e42a6b39d31965ebe5dc5f43bf6eb79e8d8`).
The Ghidra provider reports that the optional generic `current_document`
operation is not declared; this did not prevent listing the target,
decompiling functions, or retrieving instructions and references. The core
REA/Ghidra analysis path is operational; not every generic REA operation is
implemented by this provider.

## Static observations

`FUN_00417ae0` begins at VA `0x417ae0`, RVA `0x17ae0`, and its analyzed body
covers `[0x417ae0, 0x418068]` (1,417 bytes). Its Ghidra decompilation is
`ev_2d16d520fddbb71f646c4f108af32654ab6195ce2e000735f8831107b69d2709`;
the instruction listing is
`ev_5bb3dcec7e0b479d7b5f6f6ce0adc5280a0d38bb07085cd4116cbe81b5c802ec`.
Resolved caller references identify `FUN_00424f20` as the only direct caller
reported in that query (`ev_28363439a6c7d23aa459518da23f8ad37cbff4312c060b078d0138f1063e98ee`).

The observed cursor sequence is:

1. Accept mode 0 or 1; skip 9 or 10 dwords respectively.
2. Read the final header dword as a vertex count and advance by 12 bytes per
   vertex.
3. Read a face count and advance through 32-byte records. The first eight
   bytes of each record are four signed 16-bit values; the remaining 24 bytes
   are retained as opaque data.
4. Read a palette count, then advance through 32-bit values. Later code sends
   these values through a color-conversion helper.
5. Read a texture count. Each texture has three dwords followed by
   `width × height` sample bytes. The third dword is retained without a
   semantic label.
6. Return with a cursor that can precede the end of the indexed resource.

The common caller `FUN_00424f20` selects a resource slot, passes its bytes to
`FUN_00417ae0`, and advances its data cursor (`ev_a16ea924bb15e1e67a00d2ad95cea277bc904ff6ba0e59be4bf8760efba67212`).
`FUN_00424ca0` parses descriptors and selects this parser or another helper
depending on a flag (`ev_95a0766df0b069d5d404bdebf5e2e7437dd8166291920f23a42086f8636101a3`).
The higher-level `FUN_0041dd00` load path includes static resource IDs and
per-player ID values from object offset `+0x23fb8`, with a `0xbb8`-byte
per-player stride (`ev_a5bd9ab310d4eef00327f4888767ec67c1613f2590a57c0a165bbc1a40232144`).
The follow-up trace below ties this field to the executable's model/variant
table and to resources 253–356.

## Semantic mapping: per-driver selection to DAT payload

The `FUN_00421f10` pseudocode (`ev_7e07bd33cddd71dafa4eca4b318220676bc0db7a85157f0568250bf9d88d6ee`,
VA `0x421f10`, RVA `0x21f10`) loops over the configured player count, advances
player-record storage by 3,000 bytes, and calls `FUN_00407ce0` with two
selection values from each input record. `FUN_00407ce0` (`ev_8466ce9f4a8cf0e8954104b735553651350d3377cfa17607d221c7e8f1c72bd5`,
VA `0x407ce0`, RVA `0x7ce0`) uses its model-index argument to read a 28-byte
static per-model record via `FUN_0044edf0` (`ev_f95118dfeb31d74bc168c35187c101eafb67641adfe1be4cef986dd9194111e2`).
It calls `FUN_0044ee10` (`ev_42595f8b4e83779a493d884add243dce604d31df0f16c1c1ad33af250ceb0cc4`)
with the model index and the second selection value, then stores the returned
resource ID at record offset `+0xb00`. The next field, `+0xb04`, receives a
per-model float from `FUN_0044ee80` (`ev_1d83b6a144c6f91479e10e9cbd0a24a413b9f29250c31790743feab988b46123`);
its exact meaning is unknown.

The lookup's table operands were read directly from Ghidra's initialized
memory. `DAT_0046c990` contains the 13 variant offsets `0..12`
(`ev_6d403eadd4f390bcca495a4775254b1173e05eebd61fab87b3213336327e143e`).
The 104 dwords beginning at `DAT_0046c9c4` form eight 13-entry model rows
(`ev_8227edc26da00cd116dedb396c625381485908496a4644c5df469f201e8ce094`):

| Model index | DAT resource IDs by variant 0–12 | Variant 0 extent (offset, length) |
| ---: | --- | --- |
| 0 | 266–278 | 305,859,398; 37,064 |
| 1 | 279–291 | 306,341,230; 45,651 |
| 2 | 253–265 | 305,363,188; 38,170 |
| 3 | 292–304 | 306,934,693; 41,331 |
| 4 | 305–317 | 307,471,996; 35,004 |
| 5 | 344–356 | 309,267,309; 40,140 |
| 6 | 318–330 | 307,927,048; 64,965 |
| 7 | 331–343 | 308,771,593; 38,132 |

For variant `-1`, `FUN_0044ee10` returns the first resource in the selected
row. For other variants, it indexes `DAT_0046c990` and then selects within
that row. The portable implementation rejects model indices outside `0..7`
and variant indices outside `-1..12`; those bounds are defensive policy
because the native function does not visibly check them. The selected ID is
stored at `+0xb00` inside each 3,000-byte player record, so it coincides with
the owner-relative `+0x23fb8` field read by `FUN_0041dd00`.

`FUN_0041dd00` pseudocode (`ev_f901d4ef038b45213a410f81da89e398744e52771a1f3c619f62f3f51e0cf57a`,
VA `0x41dd00`, RVA `0x1dd00`) copies that ID from each record using the same
3,000-byte stride, selects the DAT extent, and passes its bytes to
`FUN_00424f20` (`ev_f6f4dfc1bc3f46a93abc0cc0f188d9ae6e1d6bac82cfc122fb2e914bad022ffc`,
VA `0x424f20`, RVA `0x24f20`). That function allocates the next parser slot,
calls `FUN_00417ae0` with the resource bytes, and returns the slot index.
`FUN_0041dd00` stores that index at driver-record offset `+0x7ec`.

The later per-driver loop in `FUN_0041fce0` (`ev_40f72955d210e5b95245edc24a0bce82d621f93eae8f290e02c366eadf5a450e`,
VA `0x41fce0`, RVA `0x1fce0`) reads the index from the same `+0x7ec` field.
It fetches the parser object from `owner + 0x22de0 + index × 4`, the same
resource-slot table used by `FUN_00424f20` because its manager pointer is
`owner + 0x843c` and `0x843c + 0x1a9a4 = 0x22de0`.
`FUN_00417950` (`ev_c58ae1f05db6fc96ee2474734989ff9c8b9c8e8b9cf5a6bd212ad8bc96c76968`,
VA `0x417950`, RVA `0x17950`) reads geometric bound fields from that loaded
object. `FUN_00408110` (`ev_b2cf93dca761ebe7021ce7a6a186526a88aa625d4597c319fa0968f1f56b2c6f`,
VA `0x408110`, RVA `0x8110`) uses those values to derive scaled extents, and
`FUN_0040c100` (`ev_53ed41510131c3ace90fd27d2a6b4265abcb1c68e201d3e654fb73c55a348e79`,
VA `0x40c100`, RVA `0xc100`) initializes repeated coordinate/vector fields
in the same driver record. This joins selected DAT ID, parsed in-memory slot,
and a downstream per-driver geometry consumer.

The Ghidra body for `FUN_00417ae0` (`ev_44dd17e8b39b83030956646b00c61f64e66db15ae37e7b01103d7670ab1daafb`)
shows the parser creating and retaining vertex, face, palette, and texture
tables in its in-memory object. The portable parser reproduces only the
bounded structural view; it does not re-create the original allocations,
color conversion, or rendering.

This is strong static evidence that IDs 253–356 are per-driver model
resources, and a strong interpretation that they are vehicle models. The
`Fahrer` driver setup screen supports that interpretation at the application
level. The picker correlation below identifies two visible choices; the other
model rows and official semantics for the 13 variants remain unknown.

## Visible vehicle choice to model row

The isolated Xvfb capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T135829Z-720630/screen.png`
shows the car picker with the description beginning `Micro`. In the later
capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T140149Z-721594/screen.png`,
one private-display XTEST click at `(530, 373)` on the right arrow changes the
description to `Kleinwagen`. The corresponding `click-input-8.log` records the
focused X11 window and coordinates. These are observed UI states; the original
screens remain ignored local artifacts.

`FUN_00402590` (VA `0x402590`, RVA `0x2590`) reads the picker value at
`param_1 + 0x1820`, adds `0xb0`, resolves that localized text ID with
`FUN_00426c70`, and places the resulting string in UI element `0x53a`
(`ev_12ffe2dbeb2018a8920da22d45167a7f01da512cef0d61627402470e25018188`).
The resolver searches localized rows by numeric ID and selects the active
language (`ev_98ee786cddc89562f548fbb6e9f7d8d6225c45a0ffce33fbd168ac16cdfdb537`).
The initialized string table associates IDs `0xb0` and `0xb1` with these
visible descriptions:

| Screenshot description | Text ID | German string address | Derived model index | Default DAT ID | DAT extent (offset, length) |
| --- | ---: | ---: | ---: | ---: | ---: |
| `Micro` | `0xb0` | `0x46b17c` | 0 | 266 | 305,859,398; 37,064 |
| `Kleinwagen` | `0xb1` | `0x46b12c` | 1 | 279 | 306,341,230; 45,651 |

The rows are resolved from initialized data at `0x469bd8` (`0xb0`,
English/German pointers `0x46b1b8`/`0x46b17c`) and `0x469be4` (`0xb1`,
English/German pointers `0x46b158`/`0x46b12c`). Evidence is
`ev_7207036503ad02168b99c809d0f82f73bedffaf91eb906ca1e2e4bd27ade34ec`
for the row bytes, `ev_7a05cce2452560382f6b01e7e9d1ed0f01be4245f676981111adc7bf122fb675`
for the `Micro` German string, and
`ev_8a48c8e19aef0a6eae00fd56769c9e2633efea3d55886408c5bf4b3281903d78`
for `Kleinwagen`. Therefore the visible descriptions identify model rows by
`text_id - 0xb0`: `Micro` is row 0 and `Kleinwagen` is row 1. This is a
verified static mapping of actual captured UI choices; it is not a value read
from live process memory.

A bounded read-only WineDbg/GDB attempt in
`analysis/raw/runtime-traces/mcr03/followup/20261101T142927Z-730469/` did not
provide valid selection state. The Wine log reports an unhandled read fault at
`0xffbc11b0` and starts its debugger; the capture shows a debugger overlay.
The GDB expressions also used an incorrect presumed object offset and read
zeros/unrelated UTF-16 text, so none of those values are evidence. The
experiment did not write process memory or change game files. The experimental
snapshot helper was removed and the attach was not repeated.

`FUN_00401f40` (`ev_92b003c8aeb16340af3b5a7d99b8f0b42bb31c967707cab569ff630c306c2433`)
copies the picker field at `+0x1820` into the selected driver record at `+0x0c`
when the purchase action commits the choice. `FUN_00421f10` then passes record
fields `+0x0c` and `+0x10` as model index and variant to `FUN_00407ce0`
(`ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0`).
The latter stores the resolved DAT resource ID at `+0xb00`
(`ev_d1e122c53dbc8928617e9eff56d4248a08d3c82c8e1e1caa1c92b9a8e7e1295d`),
using `FUN_0044ee10` and the executable-resident table
(`ev_cf842f2023fad28e21b4f235ed8203cbf2cd5449f53d49523db4109ea395cd3d`).
For `variant == -1`, that function selects the first ID in the row, so the
two visible choices map to default IDs 266 and 279 and to the extents shown
above. `FUN_0041dd00` resolves that ID to archive bytes, passes them through
`FUN_00424f20` to `FUN_00417ae0`, and stores the parser-slot index at driver
record `+0x7ec`, as described above.

The screenshots were captured before clicking `Auto kaufen`; no driver record,
variant field, resource slot, or runtime pointer was read from memory. A new
driver record is initialized with model and variant values `-1` by
`FUN_00418da0` (`ev_2af7bd631c59295bf185821308fa9beb9270940a101d23d6832399d806885fc7`).
Because the picker shows no variant control and `FUN_0044ee10(-1)` selects the
row's first resource, `variant == -1` is the default-path inference for a new
driver, not a runtime observation of either screenshot.

## Geometry and native bounds correlation

`FUN_00417ae0` copies each payload's three 32-bit coordinate words into an
internal 28-byte vertex record. `FUN_004237c0` creates the object in the same
resource-slot table used by `FUN_00424f20` and sets its `+0x18` flag to `2`
when called with a nonzero flag
(`ev_d84d845b543a9c8e838cde986bf4b869ffb40cfaef5052d0be6ed1cc58994dd1`).
At the start of per-driver setup, `FUN_0041fce0` calls `FUN_00423590` on the
resource manager, then reads each selected parser slot and calls
`FUN_00417950` before `FUN_00408110`
(`ev_3dc359a1b8a38292e6bcb2639cd5d956d90a30125ac7b47a385156e6792f427b`).
`FUN_00423590` walks the same slot table at manager offset `+0x1a9a4`
(`undefined2* + 0xd4d2`) and calls `FUN_00417690` on each object
(`ev_fadd04d9a9b8af99f7bed46105647cd22507b9f6aa506777d1efd01bfcf5ee5f`).
That method performs the mode-1 coordinate adjustment in `FUN_004176d0`
(`ev_1239811d938c85a0d3ca10e3fbbd32d864e02255a2a4fd4bc88175c13df6b4e5`)
and calls `FUN_00417830` to calculate bounds
(`ev_5e8c4db014612cecfe35d44fe6644245a58d99117ceefd22330d74bfd0b4b24e`).

For the enabled flag, `FUN_00417830` scans the first two words of each
28-byte vertex record, stores their minima at `+0x5c`/`+0x60` and maxima at
`+0x94`/`+0x7c`
(`ev_401cfbc1578182c6d7274ecd2b99a51ea3f09b977e8575ae65f6cdced58cf68d`).
`FUN_00417950` returns those four integer bounds multiplied by `0.000390625`,
then `FUN_00408110` derives per-driver extents from them
(`ev_0a19b1d46255bbfbddd62a1da2c687588f6597d85e4f2456c50fc4cc4ff6d028`,
`ev_e5ade0d7ea46a59e8cb3cf96b52b004e564c7ea7ec053a7047aba0ce62440e88`).
`FUN_004176d0` leaves coordinate word 0 unchanged but recenters words 1 and
2; therefore the first native bound pair can be checked directly against the
raw C++ vertex bounds, while the second pair is translated by native header
and object state before the consumer reads it.

For `Micro`/ID 266, the C++ inspector reports 68 vertices and raw bounds
`x=-191..192`, `y=-371..384`, `z=0..314`. The native bounds routine scans the
same first coordinate without changing it, so its corresponding first pair
is `[-191/2560, 192/2560]`, or `[-0.074609375, 0.075]`, after the
`FUN_00417950` scale. This is an independent static-consumer check of the
stored vertex interpretation. The second coordinate is shifted before native
bounds are stored; the exact live-object shift was not read. The OBJ exporter
therefore emits the original signed coordinate words and indexed faces, not
the fully transformed native render object. Axis orientation, world units, UV
interpretation, normals, and rendered fidelity remain unresolved.

The Ghidra parser copies each 32-byte face record into an internal array. The
native face path uses the four signed indices, corner-count byte, and texture
selector; observed assets contain only 3- and 4-corner records, and all
active indices resolve within the vertex table. The three bytes at `+24..+26`
go through a color-mask conversion path. The packed words at `+8..+23` remain
a UV interpretation inferred from the generated-face writer, not a confirmed
texture-coordinate format. The post-texture remainder still equals one byte
per face in all 104 assets, but no consumer of that remainder was confirmed
in the selected per-driver path. The negative result is bounded: review
covered the cursor/return in `FUN_00417ae0` (RVA `0x17ae0`) and the
resource-read, slot-dispatch, and selected per-driver preparation path through
`FUN_00424ca0` (RVA `0x24ca0`), `FUN_00424f20` (`0x24f20`), `FUN_0041dd00`
(`0x1dd00`), `FUN_0041fce0` (`0x1fce0`), and `FUN_00423590` (`0x23590`).
No use of the returned remainder was identified in those bodies. This was not
an executable-wide cross-reference proof; other callers or object paths remain
possible.

## Local archive observations

The 425-entry bounded catalog groups IDs 253–356 by a repeated eight-byte
sample prefix, but such a prefix alone does not establish a format or shared
role (`DATFILE-CATALOG.md`). Decoding the full indexed extents under the
Ghidra-derived cursor layout gives 104 mode-1 payloads in eight structural
families of 13 entries. Within each family the 13 extents have the same length
and the decoded vertex, face, and texture counts match the following values:

| Model index | IDs by variant 0–12 | Length (bytes) | Vertices | Faces | Textures |
| ---: | --- | ---: | ---: | ---: | ---: |
| 0 | 266–278 | 37,064 | 68 | 132 | 8 |
| 1 | 279–291 | 45,651 | 126 | 247 | 8 |
| 2 | 253–265 | 38,170 | 134 | 266 | 7 |
| 3 | 292–304 | 41,331 | 146 | 295 | 8 |
| 4 | 305–317 | 35,004 | 68 | 132 | 7 |
| 5 | 344–356 | 40,140 | 135 | 264 | 5 |
| 6 | 318–330 | 64,965 | 194 | 249 | 8 |
| 7 | 331–343 | 38,132 | 156 | 180 | 5 |

Every candidate has 256 palette entries, face indices within the decoded
vertex table, texture dimensions no larger than 128×128, and a trailing byte
count equal to its face count. Within every family, header and vertex bytes,
texture-record headers, and trailing bytes are identical across variants.
Each of the 12 nondefault variants changes both palette entries and texture
sample bytes. For model rows 0–6, face records are identical; in row 7, the
first difference is at payload offset 1,940, face byte `+24`, and only the
three face color bytes per record vary. Zeroing those color bytes makes the
row's geometry/face prefixes identical. These are byte-level observations;
the visible effect and intended meaning of the palette, texture, and color
changes remain unknown.

The payload shapes and loader path establish structured model data selected
per driver. The variant data is not palette-only: all rows change texture
samples, and the 331–343 row also changes face color components. This rules
out describing all variants as simple palette swaps, but does not identify
their UI semantics or any individual vehicle. No track resource has been tied
to a consumer.

The user confirms the startup sequence: the game shows its trailer, and
skipping it reaches the game's main menu. A controlled Wine capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T033814Z-663822/screen.png`
shows the initial driver-setup state with a driver-creation dialog and a
rendered track scene. A separate capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T135443Z-718628/screen.png`
shows the title screen and its `Einzelspieler`, `Mehrspieler`, `Fahrer`,
`Optionen`, `Info`, and `Beenden` buttons. Later captures reach the driver
list, single-player setup, and car picker. The picker initially displays
`Micro`; one right-arrow click changes it to `Kleinwagen`. The static
selection-to-text mapping above identifies these as model rows 0 and 1 and
connects their default variants to DAT IDs 266 and 279. In the latest
focus-helper experiment, Return was sent at 15 seconds but the 22-second
capture still showed a trailer scene, so that run is not counted as a
successful skip. See [the runtime note](MCR-03-HEADLESS-WINE.md) for isolated
runner details and artifact hashes.

## Classification and remaining uncertainty

**Observed:** the executable maps 8×13 model/variant input pairs to IDs
253–356; stores the selected ID and a returned resource-slot index in each
per-driver record; parses the selected DAT payload into an in-memory object;
and later reads that same slot to initialize geometric extents and coordinate
fields in the driver record. All 104 mapped IDs resolve to local DAT extents
and pass the bounded parser checks.

**Strong inference:** these are vehicle-model resources. The selection is
made during per-driver initialization, is adjacent to per-model numeric
parameters, and its parsed geometry bounds feed the per-driver setup path.
The car picker and the two localized descriptions provide direct application
context for rows 0 and 1. The other six rows have no recovered localized car
descriptions or official make/model names.

**Weak hypothesis:** the 13 variants are paint or appearance variants. Seven
rows preserve the bytes through face records and change palettes, but the
331–343 row diverges in its pre-palette bytes, so variants cannot be described
as color-only.

**Rejected:** treating the 13 variants as color-only copies of unchanged
geometry. The local archive test finds a pre-palette divergence at byte 1,940
within IDs 331–343.

**Observed:** the isolated picker shows `Micro`; one right-arrow click changes
the localized description to `Kleinwagen`.

**Derived from static UI and loader dataflow:** `Micro` selects model row 0 and
`Kleinwagen` selects row 1, whose default table IDs are 266 and 279. The IDs
resolve to canonical DAT extents and parser objects consumed by per-driver
setup. This uses the actual visible descriptions plus verified Ghidra data
flow; neither field values nor pointers were read from the running process.

**Inferred:** a newly initialized driver's variant is `-1`, which selects
variant 0. The screenshots do not establish the runtime record contents or
whether the picker selection was committed.

**Unresolved:** the exact live variant and parser-slot values for either
screenshot, the native second-coordinate recentering input, full renderer
behavior, the track resource behind the menu scene, and gameplay compatibility.

## Implementation and validation

The portable parser is specified in
[`ASPHALT-DUELL-MESH-PAYLOAD.md`](../../formats/ASPHALT-DUELL-MESH-PAYLOAD.md)
and implemented by `decode_asphalt_duell_mesh_payload()` in
`src/formats/asphalt_duell_mesh_payload.cpp`. It uses explicit little-endian
reads, bounded count/extent checks, borrowed spans for opaque/sample data, and
typed errors. Defensive limits (64 MiB per payload, 1,048,576 palette entries,
4,096 textures) are parser policy, not original-engine limits. Bytes beyond
the function's observed cursor are surfaced as unconsumed data.

The 8-by-13 selection map is specified in
[`ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md`](../../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md)
and implemented by `asphalt_duell_vehicle_model_resource_id()` in
`src/formats/asphalt_duell_vehicle_resource_map.cpp`. The synthetic
`asphalt-duell-vehicle-resource-map` test checks the full table, default
variant, and rejected bounds. The optional archive test resolves each table
entry through `DatfileIndex::entry()` before parsing the corresponding local
payload.

`tests/formats/mesh_payload_test.cpp` covers modes 0 and 1, integer vertex access,
face fields, bounds, and truncated/oversized inputs. The optional local
archive test `tests/formats/mesh_payload_asset_test.cpp` verifies all 104 candidate
payloads, signed-coordinate bounds, face-index bounds, triangle/quad shape,
texture selectors and samples, pre-palette family differences, and palette
variation. CTest invokes asset tests through
`analysis/scripts/run_canonical_dat_asset_test.py`, which checks the pinned
DAT SHA-256 before reading it and returns skip code 77 when local data is
absent.

`analysis/scripts/verify_vehicle_resources.py` independently parses the
hash-pinned PE32 tables using VA-to-RVA-to-file translation, compares all 104
IDs against the C++ source table, and checks all 104 local DAT records. It
reports family bounds and aggregate face-field counts. The C++
`mcr_vehicle_mesh_inspect` utility reads one mapped model/variant and can
write a local OBJ containing signed-int vertices and indexed triangles or
quads. This is a diagnostic geometry view; confirmed units, axes, texture
coordinates, normals, and renderer behavior remain unresolved.

For the pinned local inputs, reproduce the independent verification and the
two captured default-model inspections with:

```sh
python3 analysis/scripts/verify_vehicle_resources.py \
  original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
build/dev/mcr_vehicle_mesh_inspect extracted/asphalt-duell/datfile.dat 0 -1
build/dev/mcr_vehicle_mesh_inspect extracted/asphalt-duell/datfile.dat 1 -1
```

OBJ exports contain geometry decoded from proprietary Asphalt Duell game
assets. Keep these derived files local; do not commit or publish them. Export
to the dedicated `analysis/raw/vehicle-preview/` directory, which is excluded
by the `/analysis/raw/` rule in `.gitignore`. Do not write generated meshes to
tracked directories.

OBJ export writes only to that ignored local directory, for example:

```sh
build/dev/mcr_vehicle_mesh_inspect extracted/asphalt-duell/datfile.dat \
  0 -1 --obj analysis/raw/vehicle-preview/model-0.obj
```

Reproduce the headless checks with:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

The archive-dependent checks are `datfile-index-local-asset`,
`record-chain-local-asset`, and `mesh-payload-local-asset`; each hashes the
canonical DAT before running. The independent verifier also checks the
executable hash and PE table translation. The synthetic checks include
`asphalt-duell-mesh-payload` and `asphalt-duell-vehicle-resource-map`.
Together with the independent verifier, they check the recovered lookup
against the pinned executable and all mapped DAT extents. Static UI mapping
connects the two visible descriptions to rows 0 and 1; these checks do not
prove the full renderer or gameplay fidelity.

The independent PE/DAT verifier and local-archive tests cross-check every
table entry against its indexed resource extent. The UI captures show the menu
flow and visible change from `Micro` to `Kleinwagen`; static text lookup and
loader dataflow derive rows 0/1 and default IDs 266/279. The exact live variant
and resource-slot values remain unobserved. The build and test results for the
current tree are recorded with the PR update.
