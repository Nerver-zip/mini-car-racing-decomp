---
title: "MCR-14 Course Navigation Data"
summary: "Static reconstruction of the course route records, derived opponent vectors, and controller object list."
category: evidence
status: current
tags:
  - opponents
  - route
  - course-data
---

# MCR-14 Course Navigation Data

## Scope and reference identity

This note recovers the course data handed to the original computer controller
and adds a portable native view of the data used at that boundary. It does not
recover the controller's full decision algorithm.

The reference files are the pinned Asphalt Duell executable with SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and the
canonical `datfile.dat` with SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The analysis used GNU C++ `g++ (GCC) 16.2.1 20260810` and GNU Binutils
`objdump 2.47`. The executable and DAT are read-only local reference inputs.

## Observed in the executable

The controller initializer at RVA `0x3530` (`FUN_00403530`) receives the
loaded course object. VA `0x40355b..0x403569` copies course `+0x3e98` to
controller `+0x154`. VA `0x40356f..0x40357b` copies course `+0x3f50` to
controller `+0x15c`. VA `0x403581..0x403587` copies course `+0x3f70` to
controller `+0x158`. VA `0x403839..0x40384b` copies course `+0x3f28` and
`+0x3f20` to controller `+0x210` and `+0x20c` respectively.

The course loader at RVA `0x4c6f0` publishes the route record count at course
`+0x3f50` and the resource-backed 60-byte record array at `+0x3e98` (VA
`0x44ca7a..0x44ca8c`). `FUN_0044cc50` (RVA `0x4cc50`) builds the derived
navigation array at `+0x3f70`. It stores one 20-byte result per route record
(VA `0x44cc6f..0x44cc89` allocates and sets the destination; VA
`0x44cca9..0x44cd46` computes the point, direction and length).

The derived fields are supported by the instruction order. The loader uses
the record's XY endpoints at offsets `+0x00/+0x04` and `+0x0c/+0x10`, plus
parameters at `+0x18/+0x1c`. It computes the point at the first parameter,
the XY segment between the two parameters, its length, and its unit direction.
Intermediate differences and the point/vector are spilled as binary32 before
later operations. The CRT sets 53-bit x87 precision at VA `0x4533ad` through
`_controlfp`, so the native builder uses `double` between those float stores.
The result table stores target X/Y at `+0/+4`, unit X/Y at `+8/+0xc`, and
segment length at `+0x10`. The Z coordinates do not enter this derived
navigation table. The length is stored as binary32 at VA `0x44cd17`, then both
direction divisions read that stored DWORD as their divisor at `0x44cd25` and
`0x44cd39`. The divisor is rounded to binary32 before the unit components are
computed.

The controller reads the route graph at RVA `0x3870` (`FUN_00403870`). It
compares the signed route checkpoint at record `+0x24` with car progress at
`+0xad4` (VA `0x403910..0x403920`). It follows signed halfword links at
`+0x2c/+0x2e` and `+0x30/+0x32` while comparing route progress (VA
`0x40395d..0x403971`, `0x4039b8..0x4039d5`). The byte fields at `+0x29` and
`+0x2a` are compared with one using signed `jle` branches before choosing
between the corresponding link pair (VA `0x403a47..0x403ac9` and
`0x403b23..0x403ba9`). The byte at `+0x28` is tested for nonzero at VA
`0x403ec2..0x403ed9`. The float at `+0x34` is read by the controller at VA
`0x403edf..0x403f00` and later contributes to its target calculation. These
reads support the API's signed `forward_count` and `backward_count`, signed
link pairs, boolean flag, and opaque `field_34`. Calling the `+0x2c` link chain
the forward path and the `+0x30` chain the backward path is an interpretation
of their observed progress traversal.

The course loader at RVA `0x4cc50` creates the controller object list at course
`+0x3f20`. It copies seven dwords (28 bytes) for each source interactive
record whose type at `+0x18` is 3 or 4, incrementing the count at `+0x3f28`
(VA `0x44cd7e..0x44cdb7`). The controller initializer copies this list to
`+0x20c/+0x210`. `FUN_00404bb0` (RVA `0x4bb0`) searches this list for type 3
and compares its layer at `+0x1a` with the vehicle layer (VA
`0x404bb0..0x404be9`). The native API retains both type 3 and type 4 records
in source order, matching the constructed list.

`FUN_0044ce00` (RVA `0x4ce00`) uses each route record's byte `+0x27` as a
temporary de-duplication mark. It tests the byte at VA `0x44cef8` and sets it
at `0x44cf09`. Its ordinary return walks the collected records and clears the
marks at `0x44cf52..0x44cf64`. The 32-entry overflow branch at `0x44cf70..0x44cf79`
returns without that cleanup, so a full result list can leave marks set. The
[native query](MCR-14-CPU.md#v17-simultaneous-checkpoint-crossings)
stores marks in the race and leaves the borrowed resource unchanged.

## Native implementation

`build_opponent_course_navigation` in
`include/mcr/simulation/opponent_course_navigation.hpp` and
`src/simulation/opponent_course_navigation.cpp` accepts the existing decoded
`AsphaltDuellCoursePayloadView`. It produces a vector aligned with the raw
60-byte route records, plus the type-3/type-4 controller object list. Route
records, their opaque bytes and all other course data remain accessible from
the decoded view. The helper is independent of SDL and file access.

For the derived table it uses `double` intermediates with the observed
binary32 spill points. Static CRT analysis identifies `_controlfp(0x10000,
0x30000)` at VA `0x4533ad`, which selects 53-bit x87 precision for the process.
The runtime control word has not been captured in this investigation. An
independent runtime capture of the original `+0x3f70` table has not been
compared bit-for-bit, so exact floating-point parity remains unverified.
Zero-length route vectors preserve the original divide-by-zero IEEE direction
results. The vector length remains zero and the builder performs no invalid
memory access.

The inspection utility
`analysis/qa_harness/opponent_course_navigation_dump.cpp` decodes a local DAT
resource and prints the controller-facing records. For resource 0 it reports
73 source route records, 73 vectors and zero type-3/type-4 objects. Its first
record has checkpoint 0, link pairs `[1, 0]` and `[63, 0]`, target
`(-0.620897055, -2.25)`, direction `(1, 0)` and length 1. This is a decoded
resource observation. It does not show what decisions the controller makes
from those values.

## Tests and reproduction

The asset-free regression covers vector construction, signed route
links/counts, flag and float extraction, type filtering and ordering, malformed
span bounds, zero-length behavior, stacked faces and an early layer-query failure.
The dump utility links against the same simulation as the tests.

```sh
cmake --preset core
cmake --build --preset core --target mcr_opponent_course_navigation_tests
ctest --preset core -R '^opponent-course-navigation$' --output-on-failure
g++ -std=c++20 -O1 -Wall -Wextra -Wpedantic -Werror -Iinclude \
  -o /tmp/mcr-opponent-course-navigation-dump \
  analysis/qa_harness/opponent_course_navigation_dump.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
/tmp/mcr-opponent-course-navigation-dump /mnt/asphalt/datfile.dat 4
```

## Course 4 bridge and layer assignment

Original runs `20261212T154502Z-3069236` and `20261212T154842Z-3072388`
supply the held-out Easy lap. At tick 2244 both report P1 on layer 1,
segment 13, looking through gates 37 and 38. The R26 original-input shadow
returned steering 0.05123127 instead of 0.57312948. The stored DAT layers
for all six type-3 records are zero.

The caller at VA `0x41e69f` invokes RVA `0x21d70` before the filtered copy
at `0x41e6b5`. For **every** interactive record it fetches the ordered
face-grid cell at `0x421db4`. Three unspilled edge products must be
nonpositive (`0x421df2..0x421e4f`). The first containing face qualifies.
Later containing faces replace it only if the absolute difference from
the height returned by RVA `0x9ee0` is strictly less than the double
representation of 0.1f at `0x45cfa0`. At `0x421eda..0x421ee3` the signed
face byte becomes the record's layer word. A missing match ends the pass
at `0x421f02`. The caller proceeds with the remaining encoded layers.
The native builder applies this to private copies without changing the DAT.

This assigns the southbound deck records to layer 1. The last record at
(−0.136007, 2.205540) first enters the strict squared distance threshold
(1.6² / 2) at tick 2244. Its forward projection exceeds car +7d0,
so `0x404c4a..0x404c58` replaces the aim, then `0x404095..0x4040d0`
clips it against gate 37. The layer and aim are inferred from instructions
and the downstream command. The original internal list was not dumped.

See [the CPU matrix](MCR-14-CPU.md) for the integrated comparisons.
