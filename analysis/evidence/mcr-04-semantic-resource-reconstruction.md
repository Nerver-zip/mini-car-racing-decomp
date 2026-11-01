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
level. No model names or official semantics for the 13 variants are known.

## Local archive observations

The 425-entry bounded catalog groups IDs 253–356 by a repeated eight-byte
sample prefix, but such a prefix alone does not establish a format or shared
role (`datfile-catalog.md`). Decoding the full indexed extents under the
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
count equal to its face count. In seven families, the 13 pre-palette prefixes
(header, vertices, face count and face records) are byte-identical; for IDs
331–343, each later variant first differs from ID 331 at byte offset 1,940.
The regression test checks this exact pattern. It also confirms each later
variant's palette differs from the first variant in its family. The trailing
bytes and the full meaning of within-family variation remain unknown.

The payload shapes and loader path establish structured model data selected
per driver. Seven model rows have byte-identical header/vertex/face prefixes
across their 13 variants, with palette changes; the eighth first diverges
before the palette at byte offset 1,940. This supports an appearance-variant
interpretation, but does not prove that variants are color-only or identify
any individual vehicle. No track resource has been tied to a consumer.

The controlled Wine capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T033814Z-663822/screen.png`
follows the earlier capture of the game's trailer. One virtual Return skipped
the trailer and reached the main menu's driver setup panel, where the capture
shows a driver-creation dialog and a rendered track scene. This confirms the
post-trailer destination; it does not expose the selected model index or DAT
ID and does not establish gameplay compatibility. See [the runtime note](mcr-03-headless-wine.md)
for isolation and hash-integrity details.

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
The driver setup screen provides separate application-level context. An
alternate interpretation as another kind of per-driver visual object is not
strictly excluded by the available labels.

**Weak hypothesis:** the 13 variants are paint or appearance variants. Seven
rows preserve the bytes through face records and change palettes, but the
331–343 row diverges in its pre-palette bytes, so variants cannot be described
as color-only.

**Rejected:** treating the 13 variants as color-only copies of unchanged
geometry. The local archive test finds a pre-palette divergence at byte 1,940
within IDs 331–343.

**Unresolved:** individual vehicle names, the mapping from row numbers to
named cars, the exact runtime selection shown after the trailer, the full
renderer path, the track resource behind the menu scene, and gameplay
compatibility. The menu screenshot does not identify a resource ID.

## Implementation and validation

The portable parser is specified in
[`asphalt-duell-mesh-payload.md`](../../formats/asphalt-duell-mesh-payload.md)
and implemented by `decode_asphalt_duell_mesh_payload()` in
`src/formats/asphalt_duell_mesh_payload.cpp`. It uses explicit little-endian
reads, bounded count/extent checks, borrowed spans for opaque/sample data, and
typed errors. Defensive limits (64 MiB per payload, 1,048,576 palette entries,
4,096 textures) are parser policy, not original-engine limits. Bytes beyond
the function's observed cursor are surfaced as unconsumed data.

The 8-by-13 selection map is specified in
[`asphalt-duell-vehicle-resource-map.md`](../../formats/asphalt-duell-vehicle-resource-map.md)
and implemented by `asphalt_duell_vehicle_model_resource_id()` in
`src/formats/asphalt_duell_vehicle_resource_map.cpp`. The synthetic
`asphalt-duell-vehicle-resource-map` test checks the full table, default
variant, and rejected bounds. The optional archive test resolves each table
entry through `DatfileIndex::entry()` before parsing the corresponding local
payload.

`tests/mesh_payload_test.cpp` covers modes 0 and 1, accessor bounds, and
truncated/oversized inputs. The optional local archive test
`tests/mesh_payload_asset_test.cpp` verifies the documented archive size and
family extent anchors, all 104 candidate payloads, face-index bounds, texture
sample bounds, pre-palette prefix relationships, and palette variation. It
uses only ignored local game data and returns CTest skip code 77 if that data
is absent. The test does not recompute the DAT SHA-256; the canonical hash is
recorded above and in the artifact/catalog evidence.

Reproduce the headless checks with:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

The archive-dependent check is `mesh-payload-local-asset`; the synthetic
checks are `asphalt-duell-mesh-payload` and
`asphalt-duell-vehicle-resource-map`. Passing these checks establishes
bounded parsing and the recovered model/variant ID lookup for the pinned
artifacts, not vehicle rendering or full behavioral compatibility.

The synthetic and local-archive checks are the reproducible semantic
cross-check: every selected ID resolves to its expected index extent and all
104 payloads pass the bounded layout and relationship assertions. The Wine
main-menu screenshot is an independent application-level observation, but
does not independently identify a selected ID or model variant.

On the current tree, `cmake --preset dev`, `cmake --build --preset dev`, and
`ctest --preset dev --output-on-failure` passed; CTest reported 13/13. Running
`./build/dev/mcr_mesh_payload_asset_tests extracted/asphalt-duell/datfile.dat`
printed `validated 104 mapped vehicle-model resources in eight 13-variant
rows`. The original EXE and DAT hashes remained unchanged.
