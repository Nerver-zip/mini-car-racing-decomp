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
ties those IDs to per-driver model/variant choices; individual model names,
variant semantics, and vehicle rendering remain unresolved.

