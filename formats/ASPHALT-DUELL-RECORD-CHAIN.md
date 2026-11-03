---
title: "Variable-Step Record Chain Specification"
summary: "Structural specification of the variable-step record chain in the pinned archive, with scope and identity."
category: specification
status: current
tags:
  - format
  - records
---

# Asphalt Duell variable-step record chain

## Scope and identity

This structural specification applies to the Asphalt Duell archive whose
SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
(475,009,693 bytes), paired with executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
It describes the input layout consumed by `FUN_0043fd70` (RVA `0x3fd70`).
It does not assign a game-object, track, or vehicle type to the records.

## Observed layout

All fields below are little-endian values read by the x86 executable.

| Offset | Width | Observed use |
| ---: | ---: | --- |
| `0x00` | 4 | Preserved by `FUN_0043fd70`; no meaning recovered. |
| `0x04` | 4 | Record count. The helper tests it as a signed positive value. |
| `0x08` | `count * 4` | Slots overwritten by runtime record pointers; the helper does not read their original words. |
| `0x08 + count * 4` | variable | Start of the chained record area. |

Each record begins with 12 unknown bytes. The 32-bit value at record offset
`0x0c` is added to the current record address to locate the next record. It is
called `step_bytes` here because the code uses it as an address increment; its
meaning within the record is unknown.

```text
resource start
  +0x00  unknown u32
  +0x04  record count u32
  +0x08  count opaque 32-bit slots
  +...   record 0
           +0x00  unknown 12 bytes
           +0x0c  step_bytes u32
         record 1 begins at record 0 + step_bytes
         ...
```

In the helper, the slot loop is equivalent to:

```text
cursor = resource + 8 + count * 4
for i in [0, count):
    slots[i] = cursor
    cursor += read_u32_le(cursor + 12)
return 1
```

Ghidra instruction evidence confirms the count load at VA `0x43fd78` (RVA
`0x3fd78`), slot start at VA `0x43fd7b` (RVA `0x3fd7b`), record start at VA
`0x43fd80` (RVA `0x3fd80`), pointer write at VA `0x43fd86` (RVA `0x3fd86`),
step load at VA `0x43fd88` (RVA `0x3fd88`), and increment at VA `0x43fd8b`
(RVA `0x3fd8b`). The helper performs no allocation, file I/O, bounds checks,
or pointer-slot reads. The caller must provide writable storage containing
the resource bytes.

## Local sample validation

The helper's direct callers load 28 distinct local resources through this
layout: ID 138, IDs 158–178, ID 180, and IDs 228–232. A read-only pass over
the hash-pinned archive found:

- 28 of 28 chains end exactly at the corresponding indexed extent;
- 620 records total, with 4–42 records per resource;
- `step_bytes` values from 36 through 5,832 bytes;
- no record whose step is smaller than the 16 bytes needed to include its
  `+0x0c` field.

For the small group IDs 228–232, the local extents are:

| ID | File offset | Length | Count | Record start | Step range |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 228 | 305,318,392 | 574 | 11 | 52 | 36–50 |
| 229 | 305,318,966 | 1,524 | 6 | 32 | 244–252 |
| 230 | 305,320,490 | 4,832 | 9 | 44 | 532 |
| 231 | 305,325,322 | 2,688 | 5 | 28 | 532 |
| 232 | 305,328,010 | 2,152 | 4 | 24 | 532 |

The full list of indexed extents is in
[`datfile-catalog.json`](../analysis/evidence/datfile-catalog.json). The
optional `record-chain-local-asset` CTest reads these local extents without
writing or embedding their bytes. It skips with code 77 when the archive is
absent.

## Bounded C++ view

`decode_asphalt_duell_record_chain()` in
`include/mcr/formats/asphalt_duell_record_chain.hpp` returns a borrowed view:

- it preserves the unknown first word and opaque slot bytes;
- it treats slot contents as opaque and never rebases them into native
  pointers;
- it validates the signed-positive count and pointer-table span before
  multiplying or advancing;
- it requires at least 16 bytes before reading a record step, rejects steps
  beyond the remaining span, and requires the observed chain to consume the
  exact extent;
- it allocates no memory and performs no filesystem access.

The exact-end rule is supported by the 28 observed local examples, not by a
second game build. A future same-executable archive with legitimate trailer
fields would require revisiting that rule. The helper itself does not validate
the data and the parser is deliberately stricter than the original pointer
rewriter.

## Reproduction

From the repository root, with the local archive present:

```sh
sha256sum extracted/asphalt-duell/datfile.dat
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The build and CTest do not require the original executable. The asset test is
optional and reports a clear skip when `extracted/asphalt-duell/datfile.dat`
is missing.

## Evidence

- `FUN_0043fd70` identity: `ev_628089f2c408238aaa6c5ba02e71f1c154ee869049dcf332ebf2aeaec1e67a05`
- `FUN_0043fd70` Ghidra assembly: `ev_e0571a85d4fc79902f335eecbcddd452777dddf82aa908598fb5cfd49aab65ff`
- `FUN_0043fd70` Ghidra pseudocode: `ev_3f3d3751ef030417ca72587f651b90b84558fd9570f2cf3056f0eb9d6fb23c98`
- Direct callers: `ev_0ecdb59d26cf7fa61f3e88c7538098bd2c56b2a9dadd52bfac47e37c1a98a37f`
- The complete consumer paths and semantic limits are documented in
  [`MCR-02-STRUCTURED-RESOURCE-MAP.md`](../analysis/evidence/MCR-02-STRUCTURED-RESOURCE-MAP.md).
