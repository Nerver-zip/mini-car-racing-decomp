---
title: "MCR-11 Executable Inventory Evidence"
summary: "Provenance and validation record for the pinned Ghidra function inventory: analysis configuration, deterministic export hashes, reconciliation findings, representative function checks and known discovery gaps."
category: evidence
status: current
tags:
  - inventory
  - ghidra
  - reconciliation
  - reproducibility
  - mcr-11
---

# MCR-11 executable inventory evidence

## Scope

This note records how the MCR-11 inventory was produced from the canonical
`AsphaltDuell.exe`, what was validated, and where the snapshot's boundaries
are. The human-readable reports are
[EXECUTABLE-INVENTORY.md](../../docs/EXECUTABLE-INVENTORY.md),
[PRESERVATION-AUDIT.md](../../docs/PRESERVATION-AUDIT.md) and
[RACE-PATH-MAP.md](../../docs/RACE-PATH-MAP.md). The data schema is in
[analysis/inventory/README.md](../inventory/README.md).

No original executable bytes, extracted resources, Ghidra project or
decompiler/disassembly dump are included.

## Artifact and analysis identity

| Item | Value |
| --- | --- |
| Executable | `AsphaltDuell.exe` |
| SHA-256 | `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` |
| MD5 (Ghidra metadata) | `8acd4139849ae9444c1e9eaebb21b59a` |
| Format | PE32/x86, image base `0x400000` |
| Ghidra | 12.2 DEV, build `2026-Nov-10 2135 GMT` |
| Import mode | Headless, default analyzers |
| Analysis timeout | 900 s per file |
| Analysis wall time | About 199 s |
| Project location | Ignored `analysis/raw/ghidra-inventory/project.gpr` |
| Exporter | `analysis/ghidra/ExportFunctionInventory.java` v1.0.0 |
| Export schema | `1.0.0` |

The import log records the analyzer totals and `Analysis succeeded` for this
hash. The project was not opened interactively and no functions were created or
renamed during this milestone.

## Deterministic export

The wrapper `analysis/scripts/export_mcr_inventory.sh` runs the exporter twice
into separate temporary directories and compares all six files byte-for-byte.
The 2026-11-20 run passed:

| File | SHA-256 |
| --- | --- |
| `functions.json` | `7bb1acadb3117f5bfe4093e8e1e604e4d0da0ebbc4c901c32399f2de1a09f58c` |
| `callgraph.json` | `db9cfc1c49558f1d5d2b7d46a8dc08000101625556467c49d5f4665758a2e3c3` |
| `imports.json` | `c4b2b047cfff034942ab873bbbdac03919a5370ad54bec6b46afbd8a895902c9` |
| `gaps.json` | `e3a3fd203928d343b9f048024b6a2f5e8960754a987310ad8c11d65f8e89e394` |
| `unresolved_indirect.json` | `3f4f01ef6bda68ca0e0a34042c6569fd8a136ddb50fcc2ca7dc418e5fbb77656` |
| `metadata.json` | `04e2a682450b31af319afc1e6f64eba183708cfa32d44a2c725bde81af81dc00` |

The generated audit layer has its own hashes; they change when the manual
overlay or the rules change:

| File | SHA-256 |
| --- | --- |
| `classification.json` | `3bd9f33f20a96f5639511ae45fb88cb155a9c9693085b19726ca76cbc383c9d7` |
| `reconciliation.json` | `bad3c00da7bd6acacf27ab2e2ae5bdcd4f2453de3762a78a0a49e17bcf94bdec` |
| `preservation.json` | `f5e65b59474139a9d323e12936f15a5fddfd92fa3563906faa86754a91ad2bb3` |
| `coverage.json` | `1289aa94ea1589af6a39bf57cc1fe46ba6735bd6affc7c031fc0250f91926fcc` |
| `research_priority.json` | `a65b653a2caf8aff717af431b3dc06fa9299fd13b1c6afbe7420cfa72fa460c7` |
| `COVERAGE-SUMMARY.md` | `d1be7315ab7566f64ff4df5f2d19795d3426d15ec1cee7f19ce4d0f94b1f71cb` |

These hashes bind the committed JSON to this note. They are not a claim that
future Ghidra or rule changes produce the same files; rerun the wrapper and
update the note when the snapshot changes.

## Validation checks

The audit generator fails closed on these conditions:

1. `metadata.counts.function_manager_count` equals the exported record count.
2. `functions_total` equals the record count, and internal + external equals
   the total.
3. Primary category counts sum to the total; preservation entries cover every
   record and agree on the primary category.
4. Every internal entry satisfies `entry_va - image_base == entry_rva`.
5. Every call-graph endpoint exists in the inventory.
6. Reconciliation address categories are disjoint and their union equals the
   unique FUNCTION_MAP row-address count.
7. The generated outputs are byte-identical across two build runs on the same
   inputs (tested with synthetic fixtures).
8. Every conflicting FUNCTION_MAP implementation status has an explicit
   adjudication; adjudications cannot exceed the strongest curated row and
   unresolved conflicts use the weakest status.
9. `--check` recomputes all six generated artifacts and compares them
   byte-for-byte with the committed files; it never writes.

Current result: **validation passed with zero errors** for the pinned snapshot.

Additional checks:

- The synthetic unit suite has 19 tests covering the map parser (including rows
  with embedded `|` in responsibility and limitations), classification
  totals, merged and gap addresses, manual precedence, denominators, fidelity
  bands, status adjudication (including rejection of an optimistic or
  unresolved conflict), deterministic output, stale-artifact detection for
  changed FUNCTION_MAP/manual inputs (including a note-only manual edit), missing and hand-edited artifacts,
  working-directory independence, and a deliberately broken reconciliation.
- `python3 analysis/scripts/mcr_preservation_audit.py --check` exits 0 on the
  committed data and runs 26 representative checks (MCR-07/08/09/10 rows,
  imports, thunks, CRT samples, one unclassified function and the two
  evidence-only discovery gaps). It also reports the three adjudicated status
  conflicts and verifies the committed generated artifacts are current.
- `python3 analysis/scripts/check_docs.py` validates the documentation links
  and frontmatter before the PR.

## Representative function checks

The inventory was cross-checked against existing evidence rather than accepted
as a standalone function list.

| Evidence area | Function | Inventory observation |
| --- | --- | --- |
| MCR-07 course world | `FUN_0044c6f0` | Present, `ANALYZED`/`PARTIALLY_IMPLEMENTED` link, course loader row |
| MCR-07 tile map | `FUN_0044bd80` | Present, `PARTIALLY_IMPLEMENTED`, `verified_bounded` |
| MCR-07 face query | `FUN_0044c4c0`, `FUN_0044c640`, `FUN_0044d300` | Present and linked to the course-world section |
| MCR-08 scene | `FUN_00423c50`, `FUN_00413700`, `FUN_00413a60`, `FUN_00417830` | Present; pass order/projection/shadow rows applied |
| MCR-08 body | `FUN_004176d0`, `FUN_00417950` | Present; mode-1 bounds and start-extent evidence |
| MCR-09 loop/input | `FUN_0041efe0`, `FUN_004201b0`, `FUN_0040d2b0`, `FUN_00447f50` | Present; loop/update/input rows applied |
| MCR-10 physics | `FUN_00408590`, `FUN_00409650`, `FUN_0040a0a0` | Present; movement/barrier/contact rows applied |
| MCR-10 lifecycle | `FUN_00420fb0`, `FUN_0040ef00`, `FUN_0040d380`, `FUN_0040c9f0` | Present; countdown/damage/respawn/checkpoint rows applied |
| MCR-10 particles | `FUN_00413060`, `FUN_00413220`, `FUN_00413320`, `FUN_004399a0`…`FUN_0043aa10` | Present; runtime-observational scope applied for c3/c8 |
| MCR-10 volcanic | `FUN_0040d190`, `FUN_0040ef00` | Present; manual classification and bounded verification applied |
| Imports | `DirectDrawCreate`, `DirectInputCreateA`, `DirectSoundCreate`, DPlayX ordinals | Import thunks present with external targets |
| CRT sample | `__ftol`, `entry`, `Unwind@...`, `__global_unwind2` | Present and classified `compiler_runtime` |
| Linker thunk sample | `thunk_FUN_00429840` | Present, 5-byte linker thunk to the internal RNG helper |
| Unclassified sample | `FUN_0044aae0` | Present, 3,608 bytes, no direct WinMain path |
| Discovery gap | `0x426050` WndProc | **Not** a recognized function; inside gap `0x426050..0x42658f` |
| Discovery gap | `0x42eb50` menu event handler | **Not** a recognized function; inside gap `0x42eb50..0x42f003` |

## Reconciliation findings

- 139 FUNCTION_MAP rows contain 143 unique addresses; every row address
  resolves exactly to a recognized function (143 linked functions).
- 27 additional addresses appear only in map prose. Two are contained in
  larger Ghidra functions (`0x401a80` in `FUN_004017b0`, `0x41fc50` in
  `FUN_0041fbf0`) and one is in a gap (`0x4029ae` in
  `0x402760..0x402bd5`). The remaining 24 are exact entries.
- Five addresses have duplicate rows. Three disagree on status:
  `0x407ce0` (`ANALYZED`/`PARTIALLY_IMPLEMENTED`), `0x413320`
  (`ANALYZED`/`IMPLEMENTED`) and `0x4142e0`
  (`PARTIALLY_IMPLEMENTED`/`ANALYZED`). The audit keeps both interpretations
  visible, applies the strongest status, and flags the conflict.
- 59 distinct native source/test paths are referenced; all 59 exist in the
  repository. 24 paths are shared by more than one original function, which is
  why the reconciliation does not force a one-to-one function correspondence.
- 342 unique `FUN_` addresses are mentioned across `analysis/evidence/*.md`
  and `formats/*.md`: 332 exact entries, 5 contained in a larger recognized
  function, 5 inside code gaps, and 0 stale/missing. The five gap references
  are `0x41b490`, `0x4272e0`, `0x427d40`, `0x42e000` and `0x42eb50`.
- `FUN_0044fdf0` is recorded in the map as a profile initializer while the
  startup call path identifies it as the process `WinMain`; the audit records
  both roles and does not delete the historical finding.

## Recognition gaps

The default analysis leaves 70,333 of 372,736 executable bytes outside any
recognized function body: 48,253 code bytes in 209 ranges and 22,080 data
bytes. 45 code ranges (31,789 bytes) begin with a common x86 prologue and are
candidate missed functions, not confirmed ones.

Two evidence-confirmed routines are outside the recognized function set:
the WndProc at `0x426050` and the menu event handler at `0x42eb50`. This is
the strongest proof that the recognized function list is not the complete
binary function surface. The inventory therefore reports its function count as
snapshot-complete, never as binary-complete.

There are zero direct CALL targets outside the recognized function set; all 965
direct branch targets without a function are jump-only targets. The discovery
gap is therefore driven by indirect/callback entry points, not unresolved
direct calls.

## Limitations

- Ghidra 12.2 default analysis is one snapshot; a different Ghidra version or
  analyzer set may recognize a different function set.
- The 169 unclassified game-region functions and the 45 prologue candidates are
  not assigned speculative roles.
- 438 indirect call sites remain unresolved; static reachability cannot prove
  runtime execution.
- Category and subsystem tags are evidence classifications, not decompilation
  completeness.
- The inventory does not establish fidelity, implementation completeness, or a
  global 1:1 mapping.

## Reproduction

```sh
# Hash-checked import/analysis + deterministic export + audit.
bash analysis/scripts/export_mcr_inventory.sh --reanalyze

# Reuse the existing analyzed project.
bash analysis/scripts/export_mcr_inventory.sh

# Validate without rewriting generated data.
python3 analysis/scripts/mcr_preservation_audit.py --check

# Synthetic fixture tests (no game, Ghidra or network).
python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v
```

Local logs stay under the ignored `analysis/raw/ghidra-inventory/`. The project
directory is not committed.
