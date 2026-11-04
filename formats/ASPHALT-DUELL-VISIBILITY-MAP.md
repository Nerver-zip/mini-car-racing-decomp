---
title: "Selector-Backed Visibility Payload"
summary: "Visibility-grid subset consumed by the pinned executable, its row-run encoding and evidence limits."
category: specification
status: current
tags:
  - format
  - visibility
  - rendering
---

# Asphalt Duell selector-backed visibility payload

## Scope and evidence

This describes the visibility-grid subset consumed by the pinned
AsphaltDuell.exe SHA-256
75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af and
datfile.dat SHA-256
0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4. It does
not claim a gameplay meaning for any selected resource.

FUN_0044ed60 (RVA 0x4ed60) returns selector-backed IDs 0–39 and 41–50.
FUN_00418c10 (RVA 0x18c10) initializes the pair to (0,0), which maps to ID 0.
FUN_00419580 (RVA 0x19580) advances the pair in two update paths. The pair
and resulting ID at a captured picker frame remain unobserved.

FUN_0044c6f0 (RVA 0x4c6f0, Ghidra Evidence
ev_e0ea00ff85afaa67994dff97726ab4d1d35d5a530f146876de862659c1ada65d)
reads the relative offsets below. FUN_0044c0c0 (RVA 0x4c0c0, pseudocode
Evidence ev_6907161dbb0f1d596252d9440382b99c960cde578bf07813a44b3aa968f039d7,
assembly Evidence
ev_dba2e6b25c6381087aaa85ef86b543a544fbbde4cd6a27657778ebe81770d277)
expands the grid into row runs. It is called by the scene submission path
traced in the [MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

In the assembly evidence, VA `0x44c231` loads the signed cell byte;
`0x44c234` branches on `-1`, and `0x44c238` skips zero. The nonzero,
non-`-1` branch at `0x44c256` emits the tile-width span for 32 rows. The
indirect branch loads the cell pointer through the pointer table at
`0x44c2ac/0x44c2b4`; record row comes from byte 0 at `0x44c2bd`, end offset
from byte 2's low seven bits at `0x44c2e0`, and row-run code from byte 1's
upper three bits at `0x44c2f7`. `0x44c306` tests byte 2's high-bit terminator,
and `0x44c30b` advances to the next three-byte record. These addresses are
VAs in the hash-pinned PE image; subtract image base `0x400000` for RVAs.

## Relative layout used by the grid path

The payload begins with eight little-endian 32-bit words:

| Word | Meaning in the traced loader |
| ---: | --- |
| 4 | Relative offset of two 512-entry 32-bit tables. The 4,096-byte tail begins here. |
| 5 | Relative offset of the per-cell signed 32-bit span-pointer table. |
| 6 | Number of cells and span-pointer entries. |
| 7 | Relative offset of the five-word grid descriptor. |

At word 7, the descriptor contains a retained word followed by minimum and
maximum tile X and minimum and maximum tile Y. The one-byte signed cell codes
begin 20 bytes after the descriptor. Their row stride is max_tile_x -
min_tile_x, and the audited payloads satisfy
cell_count == row_stride * (max_tile_y - min_tile_y).

The span-pointer table has one signed relative pointer for each cell. The
native loader replaces negative values with null and adds the payload base to
nonnegative values. A cell code of -1 follows its matching pointer to a list
of fixed three-byte records. The audited selector payloads store the 4,096-byte
tail tables at the end of the payload. This audit validates that tail extent,
the grid, pointer table and each reached span list; it does not interpret the
other data consumed from the tail tables.

## Cell and packed-span behavior

In FUN_0044c0c0, one tile covers 32 horizontal pixels and 32 rows:

- Code 0 emits no covered span.
- Code -1 reads the three-byte records at that cell's span pointer until the
  high bit of byte 2 is set.
- Any other signed-byte code emits a full 32-pixel span on each row of the
  tile and is copied into the 16-bit row-run code.

For a packed three-byte record, byte 0 is the row within the 32-row tile;
byte 1 bits 0–4 are the start offset and bits 5–7 are the row-run code; byte 2
bits 0–6 are the end offset and bit 7 marks the final record. The pixel
consumer FUN_004142e0 (RVA 0x142e0) tests row-run codes against its live view
mask and uses code bit 0 to choose a palette-ramp base. The map's selected
resource and that live mask are not part of this offline payload audit.

In `FUN_004142e0` assembly Evidence
`ev_36db83f834eac8ecadabecc345778a2b87c7693116a694e82b55b66608bde9bb`, the
row-run flag test is at VA `0x41476e` and the low-bit palette-ramp choice is
at `0x414791`–`0x41479b`. The supported facts are the native bit test and
lookup behavior; the selected run code's visual/group meaning is not inferred
without the frame's live mask and matching output pixels.

## Pinned-archive audit

The bounded decoder and regression vectors are in
analysis/scripts/inspect_mcr06_visibility_resources.py and
tests/test_mcr06_visibility_decoder.py. Recreate the metadata-only report:

    python3 analysis/scripts/inspect_mcr06_visibility_resources.py \
      --dat extracted/asphalt-duell/datfile.dat \
      --output analysis/evidence/mcr06-visibility-resource-audit.json
    python3 tests/test_mcr06_visibility_decoder.py

For IDs 0–39 and 41–50, the audit decoded 50 grids and 551,660 cell bytes.
It found 61,109 indirect-span cells and 1,821,529 terminated packed records;
all reached pointers and lists remained inside their indexed payloads. The
cell-code counts are -1: 61,109, 0: 488,674, 1: 523, 2: 715, and 4: 639.
The packed record codes are 1: 395,486, 2: 139,273, 3: 11,667, 4: 1,182,861,
and 5: 92,242. No bounds or terminator failures occurred. The JSON report
contains per-resource counts and no original payload bytes.

The audit decodes every resource reachable from the static selector table. It
does not read the live pair at a picker frame, establish which resource was
selected there, capture the view mask, or apply row runs to matched vehicle
pixels. Those runtime and appearance comparisons remain open.
