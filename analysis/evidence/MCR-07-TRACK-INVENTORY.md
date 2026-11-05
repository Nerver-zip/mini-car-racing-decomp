---
title: "MCR-07 Track Selector Candidate Inventory"
summary: "Static selector-table candidate resources and per-resource runtime, geometry, native visual, and comparison coverage for the ongoing MCR-07 investigation."
category: evidence
status: in-progress
tags:
  - mcr-07
  - track-selection
  - coverage
---

# MCR-07 track inventory

## Current finding

The pinned executable contains 40 distinct ordinary selector-table resource
IDs (0–39) plus 10 distinct IDs (41–50) in the special row selected by the
getter's `-1` branch. The ordinary table has eight numeric rows, five distinct
IDs per row, and repeats those five in slots 5–9. These are **50 static
candidates**, not yet 50 UI-verified tracks.

Strings in the executable include `Liga A` through `Liga G`, `Liga I`, `Liga
J`, `Fun-Strecken`, and `Zufall`. One isolated screenshot visibly shows
`Liga G` and `Zufall`, but no row/slot-to-label mapping or complete UI traversal
has been established. Do not infer the number of selectable tracks from the
candidate table alone. ID 40 is absent from these two tables; this does not
prove it is unavailable through every possible game path.

`FUN_0044ed60` (RVA `0x4ed60`) reads 12-byte triples from ordinary table VA
`0x46cbb8` (RVA `0x2cbb8`) for row indices 0–7, and from special table VA
`0x46cf78` (RVA `0x2cf78`) for row index `-1`. The first dword is treated as
the candidate course resource ID. The other two dwords are unresolved. All
references are for EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

## Per-candidate coverage

`Geometry PASS*` means the hash-gated `course-candidate-local-asset` test
decoded and prepared that candidate's height/triangle prefix from the pinned
local DAT. It does not mean the native viewer presents the original visible
environment. The audit covered DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
and reported `TOTAL pass=50 expected=50 candidate_table_entries=50
excluded_resource=40`.

| Candidate ID | Selector row / slots | Display name and UI procedure | Original runtime / capture | Geometry PASS* | Native visual scene | Original/native comparison |
| ---: | --- | --- | --- | --- | --- | --- |
| 0 | 0 / 0, 5 | Unknown | Selected ID observed; local race capture `20261103T134051Z-1461740`; UI row/slot uncorrelated | PASS | Diagnostic height/triangles only | NOT_COMPARED |
| 1 | 0 / 1, 6 | Unknown | Selected ID observed; local race capture `20261103T134648Z-1462921`; UI row/slot uncorrelated | PASS | Diagnostic height/triangles only | NOT_COMPARED |
| 2 | 0 / 2, 7 | Unknown | Selected ID observed; local race capture `20261103T143322Z-1469380`; UI row/slot uncorrelated | PASS | Diagnostic height/triangles only | NOT_COMPARED |
| 3 | 0 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 4 | 0 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 5 | 1 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 6 | 1 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 7 | 1 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 8 | 1 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 9 | 1 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 10 | 2 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 11 | 2 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 12 | 2 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 13 | 2 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 14 | 2 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 15 | 3 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 16 | 3 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 17 | 3 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 18 | 3 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 19 | 3 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 20 | 4 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 21 | 4 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 22 | 4 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 23 | 4 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 24 | 4 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 25 | 5 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 26 | 5 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 27 | 5 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 28 | 5 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 29 | 5 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 30 | 6 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 31 | 6 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 32 | 6 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 33 | 6 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 34 | 6 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 35 | 7 / 0, 5 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 36 | 7 / 1, 6 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 37 | 7 / 2, 7 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 38 | 7 / 3, 8 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 39 | 7 / 4, 9 | Unknown | Static table only | PASS | Not reconstructed | NOT_COMPARED |
| 41 | -1 / 0 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 42 | -1 / 1 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 43 | -1 / 2 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 44 | -1 / 3 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 45 | -1 / 4 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 46 | -1 / 5 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 47 | -1 / 6 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 48 | -1 / 7 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 49 | -1 / 8 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |
| 50 | -1 / 9 | Unknown; `Zufall` association is unverified | Special table candidate only | PASS | Not reconstructed | NOT_COMPARED |

## Evidence still required

- Traverse the entire original selector UI and count the choices shown by the
  executable, including league/category labels and the special selection.
- Correlate every visible choice and its exact input procedure to the getter's
  row/slot and returned DAT resource ID.
- Capture one original gameplay frame per UI-verified track and preserve its
  run ID and local ignored capture path.
- Integrate a source-derived visual environment into the native viewer and
  make a closest-practical comparison capture for each supported track.

Until those checks are done, this is a candidate resource inventory, not a
complete original-track inventory. The background-raster trace and the current
native viewer's limitations are detailed in
[MCR-07 course-world evidence](MCR-07-COURSE-WORLD.md).
