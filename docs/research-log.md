# Research log

## Static baseline (2026-10-31)

The local Asphalt Duell ISO and loose game executable match the identities in
[`asphalt-duell-artifacts.md`](../analysis/evidence/asphalt-duell-artifacts.md).
The separate eGames build is not present. No original executable or resource
bytes are tracked. Per [ADR-0001](decisions/0001-asphalt-duell-reference.md),
Asphalt Duell is the canonical project target; cross-edition comparisons are
not required, and no equivalence to the eGames edition is asserted.

| Date | Build SHA-256 | Finding | Evidence | Confidence | Next test |
| --- | --- | --- | --- | --- | --- |
| 2026-10-31 | `75df2508…26d18af` | PE32 x86, GUI, image base `0x400000`, entry RVA `0x5326e`; imports include DirectDraw, DirectInput and DirectSound | `startup-and-platform.md` | Observed | Trace input and surface draw calls |
| 2026-10-31 | `75df2508…26d18af` | `FUN_0042c5f0` loads 425 offset/length pairs; the exact archive forms a contiguous partition | `datfile-reader.md` | Observed | Identify representative map/car payloads and codecs |
| 2026-10-31 | `75df2508…26d18af` | DirectDraw creates 640x480 surfaces and uses Blt, BltFast, Flip, and GetPixelFormat; Direct3D IIDs remain unreferenced | `startup-and-platform.md` | Observed / unresolved | Trace frame-level drawing, clipping, palettes and D3D interface paths |
| 2026-10-31 | `75df2508…26d18af` | Archive entry 139 is decoded as 16 groups × 32 row records; 16-bit 5:6:5 values are converted to DirectDraw channel masks | `datfile-reader.md` | Observed structure / inferred image-like role | Determine row-byte semantics and identify user-facing resource |
| 2026-10-31 | `710d228b…2b3355e` | `StartUp.exe` resolves `AsphaltDuell.exe` and calls `CreateProcessA` | `asphalt-duell-artifacts.md` | Observed statically | Runtime launcher behavior remains untested |

### Limits and next checks

- No original-game runtime run was attempted. The requested boundary forbids
  executing the binary, and no isolated Windows VM or dedicated Wine prefix
  was established.
- Five sampled archive windows had moderate-to-high entropy, but this does
  not identify compression. One PCM WAVE payload is validated; entry 139 has
  a color-conversion path but its image role is unknown.
- Next static work: map IDs to track/car/menu consumers, resolve entry 139's
  row-byte semantics, trace frame-level DirectDraw operations and DirectInput
  calls, and keep testing for a Direct3D interface path.
- The current C++ experiment decodes and bounds-checks only the archive index;
  it is not a game implementation or runtime compatibility claim.


## feat: catalog Asphalt Duell resources and parse entry 139 structure

Date: 2026-10-31.

Added a C++20 catalog that reuses the bounded index parser and samples each of
425 entries by seek, with a 256-byte default and 4,096-byte maximum. The checked
metadata-only JSON contains offsets, lengths, signature classifications,
sample entropy, size buckets, ID windows, and repeated-prefix ID groups. Its
SHA-256 is `2ae34bbe975ab438a92df7c873b975f15a8f6b6ef57833902589bf8ef35f1201`.
The largest repeated eight-byte sample-prefix cluster is IDs 253–356; the
prefix bytes are not recorded.

For resource 139, REA/Ghidra analysis plus exact-entry bounds checks support a
16-group × 32-row structure. Rows contain a count and three-byte records; the
last two bytes are 5:6:5 color inputs, while the first byte and coordinate
semantics remain unknown. The structural decoder consumes the full 8,757-byte
specimen but does not export pixels or identify an image, track, or vehicle.
Evidence and the MCR-02 consumer shortlist are in `analysis/evidence/`.

Validation: `cmake --preset dev`, `cmake --build --preset dev`, and
`ctest --preset dev` passed; all 7 tests passed, including synthetic malformed
payload/index cases and the bounded local archive check. The original EXE was
not executed and no payload bytes, screenshots, or previews were committed.
