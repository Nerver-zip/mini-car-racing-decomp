# Evidence: MCR-04 candidate structured payload family

- Investigation date: 2026-11-01
- Exact game edition: Asphalt Duell
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Image base: `0x400000`
- Tool: REA 6.8.0 / Ghidra 12.1.2
- Classification: binary layout and parser checks observed; resource role inferred or unknown as noted

## Question

Can a structurally repeated archive-resource group be traced to a native
consumer and decoded with a small, portable parser while keeping its semantic
identity unresolved?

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
The exact runtime values at that field have not been tied to IDs 253–356.

## Local archive observations

The 425-entry bounded catalog groups IDs 253–356 by a repeated eight-byte
sample prefix, but such a prefix alone does not establish a format or shared
role (`datfile-catalog.md`). Decoding the full indexed extents under the
Ghidra-derived cursor layout gives 104 mode-1 payloads in eight structural
families of 13 entries. Within each family the 13 extents have the same length
and the decoded vertex, face, and texture counts match the following values:

| IDs | Length (bytes) | Vertices | Faces | Textures |
| --- | ---: | ---: | ---: | ---: |
| 253–265 | 38,170 | 134 | 266 | 7 |
| 266–278 | 37,064 | 68 | 132 | 8 |
| 279–291 | 45,651 | 126 | 247 | 8 |
| 292–304 | 41,331 | 146 | 295 | 8 |
| 305–317 | 35,004 | 68 | 132 | 7 |
| 318–330 | 64,965 | 194 | 249 | 8 |
| 331–343 | 38,132 | 156 | 180 | 5 |
| 344–356 | 40,140 | 135 | 264 | 5 |

Every candidate has 256 palette entries, face indices within the decoded
vertex table, texture dimensions no larger than 128×128, and a trailing byte
count equal to its face count. In seven families, the 13 pre-palette prefixes
(header, vertices, face count and face records) are byte-identical; for IDs
331–343, each later variant first differs from ID 331 at byte offset 1,940.
The regression test checks this exact pattern. It also confirms each later
variant's palette differs from the first variant in its family. The trailing
bytes and the full meaning of within-family variation remain unknown.

The payload shapes make a geometry/texture interpretation plausible. This is
analyst inference only. No track, vehicle, menu object, or other semantic role
is confirmed, and the candidate IDs have not been connected to an observed
selection in the controlled runtime.

## Implementation and validation

The portable parser is specified in
[`asphalt-duell-mesh-payload.md`](../../formats/asphalt-duell-mesh-payload.md)
and implemented by `decode_asphalt_duell_mesh_payload()` in
`src/formats/asphalt_duell_mesh_payload.cpp`. It uses explicit little-endian
reads, bounded count/extent checks, borrowed spans for opaque/sample data, and
typed errors. Defensive limits (64 MiB per payload, 1,048,576 palette entries,
4,096 textures) are parser policy, not original-engine limits. Bytes beyond
the function's observed cursor are surfaced as unconsumed data.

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
parser check is `asphalt-duell-mesh-payload`. Passing these tests establishes
bounded parsing of the tested layouts, not behavioral compatibility or
semantic resource identity.

On this tree, `cmake --preset dev`, `cmake --build --preset dev`, and
`ctest --preset dev --output-on-failure` passed; CTest reported 12/12 tests.
The direct asset command printed `validated 104 candidate geometry/texture
payloads in eight 13-entry families`.
