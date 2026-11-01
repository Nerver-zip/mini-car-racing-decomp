# Asphalt Duell vehicle model resource map

This specification records the bounded model/variant lookup used by the
hash-pinned Asphalt Duell executable. It links the executable's per-driver
selection data to indexed `datfile.dat` resources and to the structured
payload parsed by `FUN_00417ae0`. The terms *model index* and *variant* name
the two lookup inputs; individual model identities and variant meanings are
not recovered.

## Observed lookup

`FUN_0044ee10` (VA `0x44ee10`, RVA `0x4ee10`) reads 32-bit resource IDs from
`DAT_0046c9c4`. Its first argument selects a 13-entry row. Its second argument
selects an offset from `DAT_0046c990`, whose 13 observed dwords are `0` through
`12`. A second argument of `-1` selects the first entry in the row directly.
For this build the result is the following 8-by-13 table:

| Model index | Resource IDs by variant 0–12 | Local DAT extent for variant 0 |
| ---: | --- | --- |
| 0 | 266–278 | offset 305,859,398; length 37,064 |
| 1 | 279–291 | offset 306,341,230; length 45,651 |
| 2 | 253–265 | offset 305,363,188; length 38,170 |
| 3 | 292–304 | offset 306,934,693; length 41,331 |
| 4 | 305–317 | offset 307,471,996; length 35,004 |
| 5 | 344–356 | offset 309,267,309; length 40,140 |
| 6 | 318–330 | offset 307,927,048; length 64,965 |
| 7 | 331–343 | offset 308,771,593; length 38,132 |

Variant `-1` selects variant `0`, matching the native default branch. The
portable lookup rejects model indices outside `0..7` and variants outside
`-1..12`; the original function does not visibly check these bounds, so the
rejection is a safety policy of this implementation.

## Driver-record and loader path

`FUN_00421f10` (RVA `0x21f10`) iterates the configured player count and calls
`FUN_00407ce0` (RVA `0x7ce0`) with two per-player selection values. The caller
advances the destination player-record pointer by 3,000 bytes per iteration.
In `FUN_00407ce0`, the model-index argument selects a 28-byte record from the
static table at `DAT_0046c8b0`; the model/variant lookup returns the resource
ID, which is stored at record offset `+0xb00`. The adjacent value at `+0xb04`
comes from another per-model float lookup; its exact meaning is unknown.

The first player's ID field is at object offset `+0x23fb8` from the owner
passed to `FUN_0041dd00` (RVA `0x1dd00`). That loader reads the ID once per
3,000-byte record and calls `FUN_00424f20` (RVA `0x24f20`). The helper selects
a resource slot, invokes `FUN_00417ae0` (RVA `0x17ae0`) on the DAT payload
bytes, and returns the slot index. `FUN_0041dd00` stores that index back into
the same driver record at `+0x7ec`.

The later per-driver loop in `FUN_0041fce0` (RVA `0x1fce0`) reads the index
from `+0x7ec`. It loads the parsed object from `owner + 0x22de0 + 4 × index`,
which is the same resource-slot table used by `FUN_00424f20` because
`(owner + 0x843c) + 0x1a9a4 == owner + 0x22de0`. It passes that object to
`FUN_00417950` (RVA `0x17950`), which reads its geometric bound fields;
`FUN_00408110` (RVA `0x8110`) derives scaled extents and
`FUN_0040c100` (RVA `0xc100`) initializes repeated coordinate/vector fields
in the driver record. This establishes a consumer beyond resource allocation.
The native parser reads the mode/header, vertex, face, palette, and texture
regions and builds in-memory tables; the portable parser implements the
bounded structural view and keeps opaque fields and unconsumed bytes
uninterpreted.

The call site and table layout establish that these IDs are used as per-driver
model resources. Calling them *vehicle models* is a strong static
interpretation: the lookup is set during per-player initialization, alongside
per-model numeric parameters, and the game presents a `Fahrer` (driver) setup
screen. No car make, model name, or official meaning for the 13 variants is
known. Seven families have identical bytes through their face records and
different palettes; the eighth family first diverges before the palette at
offset 1,940. This is consistent with appearance variants, but that label is
still an analyst interpretation.

## Runtime boundary

The isolated Wine run at
`analysis/raw/runtime-traces/mcr03/followup/20261101T033814Z-663822/screen.png`
shows the post-trailer main menu's driver panel, a driver-creation dialog, and
a rendered track scene. A single Return key sent after startup skipped the
trailer. The capture confirms that the game reached its driver setup/menu
state; it does not reveal which model index or DAT resource was selected, nor
does it establish later menu navigation or gameplay compatibility.

## Evidence and reproducibility

- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Ghidra code evidence: `FUN_00421f10` `ev_7e07bd33cddd71dafa4eca4b318220676bc0db7a85157f0568250bf9d88d6ee`; `FUN_00407ce0` `ev_8466ce9f4a8cf0e8954104b735553651350d3377cfa17607d221c7e8f1c72bd5`; `FUN_0044edf0` `ev_f95118dfeb31d74bc168c35187c101eafb67641adfe1be4cef986dd9194111e2`; `FUN_0044ee10` `ev_42595f8b4e83779a493d884add243dce604d31df0f16c1c1ad33af250ceb0cc4`.
- Ghidra data evidence: variant offsets at `0x46c990`, `ev_6d403eadd4f390bcca495a4775254b1173e05eebd61fab87b3213336327e143e`; resource IDs beginning at `0x46c9c4`, `ev_8227edc26da00cd116dedb396c625381485908496a4644c5df469f201e8ce094`.
- Loader/consumer evidence: `FUN_0041dd00` `ev_f901d4ef038b45213a410f81da89e398744e52771a1f3c619f62f3f51e0cf57a`; `FUN_00424f20` `ev_f6f4dfc1bc3f46a93abc0cc0f188d9ae6e1d6bac82cfc122fb2e914bad022ffc`; slot allocator `FUN_004237c0` `ev_13b290f3dac7912c83e0c67a1af619ca10b86156c719ffa410c8ad239fdd82b0`; parser `FUN_00417ae0` `ev_44dd17e8b39b83030956646b00c61f64e66db15ae37e7b01103d7670ab1daafb`; consumer `FUN_0041fce0` `ev_40f72955d210e5b95245edc24a0bce82d621f93eae8f290e02c366eadf5a450e`; bounds reader `FUN_00417950` `ev_c58ae1f05db6fc96ee2474734989ff9c8b9c8e8b9cf5a6bd212ad8bc96c76968`; extent initializer `FUN_00408110` `ev_b2cf93dca761ebe7021ce7a6a186526a88aa625d4597c319fa0968f1f56b2c6f`; record initializer `FUN_0040c100` `ev_53ed41510131c3ace90fd27d2a6b4265abcb1c68e201d3e654fb73c55a348e79`.
- The synthetic `asphalt-duell-vehicle-resource-map` test checks all 104 lookups and invalid bounds. The optional `mesh-payload-local-asset` test resolves all 104 IDs through the local DAT index and validates the corresponding payload layouts and family anchors.

These facts are specific to the two hashes above. The runtime screen supports
the menu context, not the exact ID selection. The parser and mapping do not yet
render a vehicle or prove full behavioral compatibility.
