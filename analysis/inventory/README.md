---
title: "Executable Inventory Data"
summary: "Schema, provenance and regeneration instructions for the machine-readable Ghidra function inventory, call graph, classification, reconciliation and preservation data. Read this before consuming or regenerating any JSON in this directory."
category: directory-guide
status: current
tags:
  - inventory
  - ghidra
  - data-schema
  - reconciliation
---

# Executable inventory data

This directory holds the machine-readable side of the MCR-11 inventory. The
human-readable conclusions are in
[EXECUTABLE-INVENTORY.md](../../docs/EXECUTABLE-INVENTORY.md),
[PRESERVATION-AUDIT.md](../../docs/PRESERVATION-AUDIT.md) and
[RACE-PATH-MAP.md](../../docs/RACE-PATH-MAP.md). The generated summary is
[COVERAGE-SUMMARY.md](COVERAGE-SUMMARY.md).

Two kinds of file live here and must not be confused:

| Kind | Files | Owner |
| --- | --- | --- |
| Exported from Ghidra | `metadata.json`, `functions.json`, `callgraph.json`, `imports.json`, `gaps.json`, `unresolved_indirect.json` | `analysis/ghidra/ExportFunctionInventory.java` |
| Generated audit layer | `classification.json`, `reconciliation.json`, `preservation.json`, `coverage.json`, `research_priority.json`, `COVERAGE-SUMMARY.md` | `analysis/scripts/mcr_preservation_audit.py` |
| Hand-maintained overlay | `manual_review.json` | A human reviewer; survives regeneration |

Do not hand-edit exported or generated files. Put judgments in
`manual_review.json` and regenerate.

## Canonical snapshot

- Executable: `AsphaltDuell.exe`
- SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- PE32/x86, image base `0x400000`
- Ghidra 12.2 DEV, build 2026-Nov-10 2135 GMT
- Import: default headless analyzers, `-analysisTimeoutPerFile 900`
- Exporter schema: `1.0.0`, rules: `1.0.0`

The Ghidra project and the executable are **not** in Git. The project is
created under the ignored `analysis/raw/ghidra-inventory/` directory.

## Exported files

### `metadata.json`

Program identity (file name, SHA-256/MD5, PE format, language, compiler spec,
image base), Ghidra version/build, analysis mode and timeout, source revision,
and the reconciled counts:

- `function_manager_count` — `FunctionManager.getFunctionCount()`.
- `functions_total` — records in `functions.json`; must equal the manager count.
- `functions_internal` / `functions_external`.
- `functions_thunk`.
- `external_symbols` (102 import symbols; two of them are imported code-page
  labels rather than callable functions).
- `executable_bytes` and body coverage.

### `functions.json`

One record per recognized function, in stable order (internal functions by
entry VA, then external functions by ordinal address). External imports are
recognized `Function` objects in Ghidra's EXTERNAL space; their `entry_va` is
Ghidra's external ordinal address (for example `0x00000001`), not an RVA, and
`entry_rva` is `null`.

| Field | Meaning |
| --- | --- |
| `id` | Stable identity: `fn_<entry VA>` or `ext_<external address>` |
| `entry_va`, `entry_rva` | Entry address and image-base-relative RVA (internal only) |
| `name`, `namespace`, `qualified_name` | Original Ghidra names; no semantic renaming |
| `symbol_type`, `symbol_source`, `signature_source` | Ghidra symbol metadata (`DEFAULT`, `ANALYSIS`, `IMPORTED`, ...) |
| `is_external`, `is_thunk`, `thunk_target_va` | Import/thunk status and target |
| `is_inline`, `is_noreturn`, `has_varargs`, `parameter_count`, `stack_frame_size`, `calling_convention` | Recognition and signature metadata |
| `section`, `body_blocks` | Entry memory block and blocks touched by the body |
| `body_size`, `extent_min_va`, `extent_max_va`, `extent_size`, `body_ranges` | Body address count versus start/end span; non-contiguous bodies are explicit |
| `incoming_refs`, `outgoing_refs` | Code/data/other reference counts |
| `callers` | Call/jump references **to** the entry with call-site and source function |
| `callees` | Direct callees with kind and call-site VAs |

`body_size` is the number of addresses in the body. `extent_size` is
`max - min + 1`; they differ when Ghidra recorded a non-contiguous body.

### `callgraph.json`

One normalized edge per caller/callee pair: `caller_va`, `callee_va`, `kind`
(`call`, `call_interior`, `tail_call`, `tail_call_interior`, `thunk`) and all
call-site VAs. Calls into an existing function body (shared return blocks) are
attributed to the containing function and marked `_interior`.

### `imports.json`

102 external symbols with library namespace, ordinal, symbol type and source.
`GetACP` and `GetOEMCP` are imported labels, not callable functions, which is
why `functions_external` is 100 rather than 102.

### `gaps.json`

- `memory_blocks`: PE sections and their read/write/execute/initialized flags.
- `unrecognized_ranges`: ranges of executable memory not covered by any
  recognized function body, split into `undefined`, `code_outside_function` and
  `data_outside_function`, with size, code-unit count, and the first
  instruction text for code ranges. One instruction is exported, not a
  disassembly dump.
- `direct_branch_targets_without_function`: direct CALL/JMP destinations that
  Ghidra did not model as functions, separated into `call_references` and
  `jump_references`.

### `unresolved_indirect.json`

One record per indirect control transfer: function entry, site VA, mnemonic,
flow type, one operand expression and any resolved flow targets. This supports
the "unresolved call edges" requirement without exporting decompiler output.

## Generated audit layer

- `classification.json` — primary category, confidence, rule ID, basis,
  subsystem tags, region and reference counts for every record. Category
  counts must sum to `metadata.counts.functions_total`.
- `reconciliation.json` — FUNCTION_MAP row/address resolution, merged and
  unrecognized addresses, mentioned-only and evidence-only addresses, duplicate
  rows, native path references, and a scan of every `FUN_<address>` mention in
  `analysis/evidence/` and `formats/` (exact, contained, gap, or stale),
  plus native-path groups (many-to-one implementation mappings).
- `preservation.json` — independent binary-understanding, implementation and
  fidelity dimensions for every record.
- `coverage.json` — denominators, per-scope metrics, fidelity evidence bands,
  category/subsystem breakdowns, race-path coverage, recognition gaps,
  status-conflict adjudications and validation status.
- `research_priority.json` — heuristic ranking with reasons; the final curated
  shortlist is in [PRESERVATION-AUDIT.md](../../docs/PRESERVATION-AUDIT.md).
- `COVERAGE-SUMMARY.md` — generated Markdown digest of `coverage.json`,
  including the disjoint fidelity bands and the status-conflict table.

`coverage.json` keeps `verified_any` for compatibility but defines it as the
union of `direct_bounded_or_runtime`, `indirect_only` and
`strong_equivalence`; `known_divergence` is excluded. Every band reports the
same denominator as its scope. Its `validation.deterministic_inputs` block
records SHA-256 digests of the inventory exports plus `FUNCTION_MAP.md` and
`manual_review.json`, so any curated edit invalidates the committed model until
regeneration.

## `manual_review.json`

Hand-maintained overlay. It contains:

- `classification_overrides` — primary category, confidence, subsystem tags
  and rationale, keyed by function ID (`fn_...`).
- `implementation_overrides`, `fidelity_overrides`,
  `understanding_overrides` — independent dimension overrides with scope and
  evidence.
- `status_adjudications` — explicit resolutions for conflicting FUNCTION_MAP
  implementation statuses, keyed by address, with `adjudicated_status`,
  `resolution` (`different_scopes`, `superseded`, `outdated_entry` or
  `unresolved_conflict`), rationale and evidence. A conflict without an entry
  fails validation; an entry cannot be stronger than every curated row, and an
  unresolved conflict must use the weakest observed status.
- `known_divergences` — fidelity divergence notes, optionally downgrading the
  fidelity value.
- `game_roots` — evidence-backed callbacks not reached by the WinMain call
  graph.
- `evidence_addresses` — investigated addresses that are not FUNCTION_MAP rows
  (for example the window procedure and menu event handler that are outside
  every recognized function body).
- `race_path` — the curated single-player race stages used for the separate
  race-path denominator.

Precedence is: manual override > FUNCTION_MAP row > automated rule. This is how
manual judgments survive regeneration.

## Regeneration

```sh
# Reuse the analyzed project and require two byte-identical export passes.
bash analysis/scripts/export_mcr_inventory.sh

# Re-import and re-analyze the pinned executable first.
bash analysis/scripts/export_mcr_inventory.sh --reanalyze

# Export only (the audit is run automatically by default).
bash analysis/scripts/export_mcr_inventory.sh --no-audit
python3 analysis/scripts/mcr_preservation_audit.py

# Validate without writing and verify the committed generated artifacts.
python3 analysis/scripts/mcr_preservation_audit.py --check

# Synthetic-fixture tests; no game, Ghidra or network required.
python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v
```

`--check` recomputes the complete audit model and compares all six generated
artifacts with the committed files. A missing, hand-edited or outdated file
fails with the first differing line and the regeneration command; check mode
never modifies a file.

The wrapper verifies the SHA-256 of the executable, records the source revision
in `metadata.json`, runs the exporter twice in temporary directories, compares
all six exported files byte-for-byte, and only then installs them. A failed
determinism check leaves the previous data untouched.

## What this data does not contain

No executable bytes, no decompiled functions, no full disassembly, no Ghidra
project and no extracted game resources. The inventory covers the functions
recognized by the stated Ghidra analysis snapshot; it does not prove that every
actual function in the binary has been discovered. See the
[inventory report](../../docs/EXECUTABLE-INVENTORY.md#recognition-gaps) for the
unrecognized-region analysis.
