---
title: "Format Archaeology Directory Guide"
summary: "Overview of known formats and links to individual specifications. Global navigation lives in docs/INDEX.md."
category: directory-guide
status: current
tags:
  - format
  - overview
---

# File format archaeology

The Asphalt Duell build under investigation has a confirmed fixed-size
`datfile.dat` index: 425 little-endian 32-bit offset/length pairs. A bounded
catalog is available, and resource 139 has a structural decoder whose image or
other semantic role remains unknown. See the [index and catalog
specification](DATFILE.md), the [resource-139 specification](RESOURCE139.md),
and their [evidence notes](../analysis/evidence/).

This confirmation is build-specific. No eGames Mini Car Racing executable is
currently available for comparison. Keep later format support versioned and
add only fields and decoders supported by evidence and synthetic tests.

The [Asphalt Duell variable-step record-chain specification](ASPHALT-DUELL-RECORD-CHAIN.md)
describes the structure rewritten by `FUN_0043fd70` (RVA `0x3fd70`). Its
resource role and record fields remain unknown; the C++ view preserves opaque
bytes and does not rebase file values into pointers.

The [mode-resource payload specification](ASPHALT-DUELL-MESH-PAYLOAD.md)
documents the bounded cursor layout consumed by `FUN_00417ae0` (RVA
`0x17ae0`). It parses the 104 resources in IDs 253–356 while preserving
opaque fields. The [vehicle resource map](ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md)
ties those IDs to per-driver model/variant choices. Static picker-text lookup
verifies the names of rows 0 and 1 (MCR-04); MCR-05 screen captures show
`Meloreas` and `Hengst` at six and seven picker steps, with their row 6 and 7
association inferred. Variant semantics remain unresolved. The MCR-05/MCR-06
viewer renders these payloads as a diagnostic, which does not establish
original rendering parity.

The [selector-backed visibility payload specification](ASPHALT-DUELL-VISIBILITY-MAP.md)
documents the visibility-grid subset consumed by the pinned executable, its
row-run encoding and its evidence limits.

The [AR texture-bank specification](ASPHALT-DUELL-TEXTURE-BANK.md) documents
the sequential `AR` banks and their type-0 RGB565 frames. DAT 138 is the current
lead for the destruction particle textures, while the bank semantics and the
type-1 encoding remain unverified.

The [course-world payload specification](ASPHALT-DUELL-COURSE-WORLD.md)
documents the height-field and indexed-triangle prefix loaded from the three
runtime-correlated course resources plus the partially recovered visible
tile-map pattern stream. One course-0 background state is composed and
compared; its full raster and remaining resource structures are not yet
reconstructed.

The [frontend image payload](ASPHALT-DUELL-FRONTEND-IMAGE.md) documents an
inferred palette/run interpretation for DAT resources 140-144 and 153. Its
resource bounds and candidate scene content are checked locally; exact image
decoding remains unverified.

The [MSD0 intro format](ASPHALT-DUELL-MSD.md) documents the paired video/audio
records and the bounded native English intro decoder/player. All 3,650 frames
in pinned entry 358 decode to the native RGB565 surface; original mask, pixel
and audiovisual parity remain open.


- [Course preview sprites](ASPHALT-DUELL-COURSE-PREVIEW.md): selector overlays and RGB565 blending.

The [course preview sprites](ASPHALT-DUELL-COURSE-PREVIEW.md) document the
selector overlay records and RGB565 blend.

The [frontend dialog templates](ASPHALT-DUELL-DIALOGS.md) document the
RT_DIALOG layout, caption table and control drawing rules of the frontend.
