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

