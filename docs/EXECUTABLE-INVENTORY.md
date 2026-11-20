---
title: "Executable Function Inventory"
summary: "Complete inventory of the functions recognized by the pinned Ghidra analysis of Asphalt Duell, with classification, call-graph metadata, executable accounting, recognition gaps, and reconciliation against the manually curated function map."
category: tracking
status: current
tags:
  - inventory
  - ghidra
  - classification
  - call-graph
  - reconciliation
---

# Executable function inventory

This is the human-readable report for the MCR-11 inventory. It is generated
from the same data as [PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md) and
[RACE-PATH-MAP.md](RACE-PATH-MAP.md), but it is **manually reviewed prose**;
the numbers come from [analysis/inventory/coverage.json](../analysis/inventory/coverage.json)
and the generated [coverage summary](../analysis/inventory/COVERAGE-SUMMARY.md).

## Executive answer

**How many procedures does Ghidra recognize in Asphalt Duell?**

**1,359 function records**: **1,259 internal functions** in `.text` and **100
external imported functions**. The import table has 102 symbols; `GetACP` and
`GetOEMCP` are imported labels rather than callable functions. Of the internal
functions, 15 are thunks: 7 forward to imports and 8 are linker/compiler
thunks. The analysis also recognizes 464 compiler-runtime routines (including
static CRT helpers and exception-unwind handlers).

**How many can we confidently attribute to the game?**

**619 application routines**: **562 primary game-logic functions** and **57
platform-integration routines**. Attribution confidence is not uniform:

- 149 game-logic functions are high confidence, most of them because they are
  in the manually curated [FUNCTION_MAP.md](FUNCTION_MAP.md) or have direct
  evidence-backed call-graph placement;
- 413 game-logic functions are medium confidence: they sit in the game code
  region and are reachable from the process `WinMain`, but their individual
  behavior has not been investigated;
- 38 platform functions are high confidence and 19 are medium confidence;
- **169 game-region functions remain unclassified** because they are not
  reachable from `WinMain` through direct call edges and have no curated
  evidence. They are candidate callbacks, virtual methods, or entries that
  Ghidra did not discover. They remain in every whole-executable denominator.

Attribution confidence within the 619 is **187 high** (149 game-logic + 38
platform), **432 medium** (413 + 19), with the remaining **169 unclassified**
and **571 import/compiler-runtime records not applicable** to application
reconstruction.

**What portion have we investigated, implemented, and genuinely verified?**

No global 1:1 preservation is claimed. The defensible statements are:

| Scope | Denominator | Investigated | Implemented (any) | Verified (any) |
| --- | ---: | ---: | ---: | ---: |
| Whole executable | 1,359 | 156 (11.5%) | 106 (7.8%) | 74 (5.4%) |
| Internal functions | 1,259 | 156 (12.4%) | 106 (8.4%) | 74 (5.9%) |
| Application functions | 619 | 155 (25.0%) | 105 (17.0%) | 73 (11.8%) |
| Game-logic functions | 562 | 140 (24.9%) | 95 (16.9%) | 73 (13.0%) |
| FUNCTION_MAP-linked functions | 143 | 143 (100%) | 95 (66.4%) | 69 (48.3%) |
| Curated race-path functions | 61 | 61 (100%) | 42 (68.9%) | 35 (57.4%) |

Here **implemented (any)** means partial, implemented, or intentionally
replaced by portable platform functionality. **Verified (any)** is an aggregate
union of three disjoint evidence bands: direct bounded/runtime comparisons,
indirect-only capture evidence, and strong whole-routine equivalence. Unit-test
success and a compile pass do not count. It is not a claim of whole-routine or
whole-game behavioral equivalence.

| Scope | Denominator | Direct (bounded/runtime) | Indirect only | Strong eq. | Known divergence | Verified (any) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Whole executable | 1,359 | 67 (4.9%) | 7 (0.5%) | 0 (0.0%) | 2 (0.1%) | 74 (5.4%) |
| Internal functions | 1,259 | 67 (5.3%) | 7 (0.6%) | 0 (0.0%) | 2 (0.2%) | 74 (5.9%) |
| Application functions | 619 | 66 (10.7%) | 7 (1.1%) | 0 (0.0%) | 2 (0.3%) | 73 (11.8%) |
| Game-logic functions | 562 | 66 (11.7%) | 7 (1.2%) | 0 (0.0%) | 2 (0.4%) | 73 (13.0%) |
| FUNCTION_MAP-linked functions | 143 | 64 (44.8%) | 5 (3.5%) | 0 (0.0%) | 2 (1.4%) | 69 (48.3%) |
| Curated race-path functions | 61 | 32 (52.5%) | 3 (4.9%) | 0 (0.0%) | 2 (3.3%) | 35 (57.4%) |

The two `known_divergence` functions are excluded from every verification band.
See [PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md) for the independent dimensions
and exact vocabulary.

## Reference snapshot and method

- `AsphaltDuell.exe`, SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- PE32/x86, image base `0x400000`
- Ghidra **12.2 DEV**, build 2026-Nov-10 2135 GMT
- Headless import with the default analyzers and
  `-analysisTimeoutPerFile 900`; analysis completed in about 199 seconds
- No functions were created, renamed, or deleted by this milestone

The exporter (`analysis/ghidra/ExportFunctionInventory.java`) reads the
program's `FunctionManager`, symbol table, memory blocks, reference manager and
listing. It writes addresses, sizes, symbol metadata and reference
relationships only: no executable bytes, decompiler output, or full
disassembly. The Ghidra project lives under the Git-ignored
`analysis/raw/ghidra-inventory/`.

The export was run twice and all six files were byte-identical. The exporter
records `FunctionManager.getFunctionCount()` and the audit fails if it does not
equal the number of exported records. See
[analysis/inventory/README.md](../analysis/inventory/README.md) for the schema.

```sh
bash analysis/scripts/export_mcr_inventory.sh
python3 analysis/scripts/mcr_preservation_audit.py --check
python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v
```

## Recognition totals

| Measure | Count |
| --- | ---: |
| Function records | 1,359 |
| Internal functions (`.text`) | 1,259 |
| External imported functions (EXTERNAL space) | 100 |
| Import symbols (including two labels) | 102 |
| Thunks | 15 |
| — import thunks | 7 |
| — linker/compiler thunks | 8 |
| Compiler-runtime routines | 464 |
| Application routines (`game_logic` + `platform_integration`) | 619 |
| Unclassified game-region candidates | 169 |
| FUNCTION_MAP rows | 139 |
| Unique FUNCTION_MAP addresses | 143 |
| Recognized functions linked to FUNCTION_MAP | 143 |

Sections: all 1,259 internal functions have entries in `.text`; all 100
external functions are in Ghidra's EXTERNAL space. There are no recognized
functions in `.data`, `.rdata`, `.rsrc`, or the import tables.

### Function body size versus address span

`body_size` is the number of addresses in the Ghidra function body. The export
also records `extent_min_va`, `extent_max_va`, `extent_size` and the explicit
`body_ranges`. This avoids treating a non-contiguous body as a contiguous span.
Most bodies are contiguous; the separate fields are retained so future
inventory diffs can distinguish the two.

## Classification

Primary categories are mutually exclusive and sum to 1,359:

| Primary category | Count | High confidence | Medium | Low | Meaning |
| --- | ---: | ---: | ---: | ---: | --- |
| `external_import` | 100 | 100 | 0 | 0 | Imported API functions |
| `import_thunk` | 7 | 7 | 0 | 0 | Internal jumps to imported APIs |
| `compiler_runtime` | 464 | 271 | 193 | 0 | Static CRT, x87/math helpers, unwind handlers, linker thunks |
| `platform_integration` | 57 | 38 | 19 | 0 | Win32/DirectDraw/DirectInput/DirectSound/DirectPlay and dialog/window glue |
| `third_party_library` | 0 | 0 | 0 | 0 | No embedded third-party library was identified |
| `game_logic` | 562 | 149 | 413 | 0 | Application/game behavior |
| `unclassified` | 169 | 0 | 0 | 169 | Game-region candidates with no defensible attribution |
| **Total** | **1,359** | **565** | **625** | **169** | |

The classification rules and their counts:

| Rule | Count | Evidence |
| --- | ---: | --- |
| `R-EXT` | 100 | Symbol is an imported external function |
| `R-ITHUNK` | 7 | Body forwards to an external import ordinal |
| `R-LINKTHUNK` | 8 | Linker thunk to an internal target; no application logic |
| `R-CRT-REGION` | 456 | In the statically linked runtime block after the import-thunk table; named CRT/unwind symbols or connected to them |
| `R-GAME-MAP` | 130 | Curated FUNCTION_MAP evidence |
| `R-MANUAL` | 39 | Manually adjudicated classification with a recorded rationale |
| `R-PLATFORM-API` | 25 | Direct Win32/DirectX-family API calls |
| `R-PLATFORM-THIN` | 12 | Thin Kernel32 wrapper |
| `R-GAME-REACH` | 413 | Game code region and reachable from WinMain through direct call edges |
| `R-GAME-UNREACHED` | 169 | Game code region but no direct WinMain path and no curated evidence |

The runtime boundary is structural evidence, not a convenient address range:
the import-thunk table starts at RVA `0x50bc0`, the statically linked runtime
block begins at RVA `0x51ee0`, and the named CRT symbols (`__ftol`,
`__global_unwind2`, `_strncmp`, `entry`, `Unwind@...`) and their call graph
sit inside it. A function in that block still needs a symbol or call-graph
connection; the region alone does not label it.

`third_party_library` is **0 identified**, not proven absent. DirectX is
imported, not embedded. Ghidra's named signatures in this binary are Visual
C/C++ runtime symbols. No static-library fingerprint (zlib, libpng, Lua, Bink,
etc.) was established in this pass.

### Subsystem tags

Tags may overlap and are **not** part of the primary totals. They are emitted
when the FUNCTION_MAP text, a manual review, or the import library gives
evidence. Counts include incidental mentions in a curated row, so they are a
navigation aid, not a claim that every tagged function belongs exclusively to
that subsystem.

| Subsystem | Tagged functions | Implemented (any) | Verified (any) |
| --- | ---: | ---: | ---: |
| rendering | 63 | 48 | 29 |
| resources | 32 | 9 | 6 |
| startup | 28 | 14 | 14 |
| physics | 26 | 19 | 20 |
| windowing | 23 | 2 | 0 |
| collision | 22 | 16 | 14 |
| persistence | 22 | 10 | 11 |
| audio | 21 | 8 | 6 |
| vehicle_data | 17 | 15 | 12 |
| menus | 15 | 0 | 0 |
| camera | 12 | 11 | 8 |
| hud | 12 | 9 | 8 |
| input | 12 | 5 | 2 |
| particles | 12 | 10 | 10 |
| networking | 9 | 0 | 0 |
| race_lifecycle | 7 | 4 | 3 |
| timing | 6 | 1 | 0 |

The windowing and menu tags are dominated by platform glue and are not
reconstructed as game UI. Networking is DirectPlay import/use evidence only.
`Verified (any)` in this table uses the same union definition as above (direct,
indirect-only and strong equivalence); subsystem tags overlap, so the rows do
not sum to the whole-executable totals.

## Call graph and references

- 2,518 normalized caller/callee edges.
- 2,477 direct `call` edges, 25 `tail_call_interior`, 1 `tail_call`, and 15
  `thunk` edges.
- 226 edges reach imported functions through the IAT.
- 4,123 recorded call sites; 438 unresolved indirect control transfers
  (virtual calls, function pointers, and dispatch tables). Each unresolved site
  is exported with its function entry, site VA, mnemonic, flow type and operand
  expression.
- Every recognized function carries incoming and outgoing code/data reference
  counts and explicit caller/callee call-site VAs.
- There are **zero direct CALL targets outside the recognized function set**
  in this snapshot. All 965 direct branch targets that Ghidra did not model as
  functions are jump targets (`call_references = 0`), so the discovery gap is
  not caused by unresolved direct calls.

## Recognition gaps

Ghidra's default analysis does not recognize every actual function. The
executable accounting makes this visible instead of hiding it:

| Measure | Bytes |
| --- | ---: |
| Executable section bytes | 372,736 |
| Bytes inside recognized function bodies | 302,403 (81.1%) |
| Bytes outside any function body | 70,333 (18.9%) |
| — code outside function bodies | 48,253 |
| — data outside function bodies | 22,080 |
| — undefined bytes outside bodies | 0 |

The 48,253 code bytes form 209 disassembled ranges of at least one instruction.
**45 ranges (31,789 bytes) begin with a common x86 function prologue**
(`PUSH EBP`, `SUB ESP,...`, `PUSH EBX/ESI/EDI`, `MOV EDI,EDI`, or a SEH
`PUSH -1`) and are likely missed functions, but they are **candidates, not
confirmed functions** and are excluded from the 1,359 count.

Concrete confirmed examples, found by comparing existing evidence against the
gap list:

- **`0x426050` — window procedure (WndProc).** It is a 1,344-byte code range in
  a gap, with a normal function prologue, and it is the WndProc referenced by
  the MCR-10 start-grid evidence. It is not in Ghidra's function manager.
- **`0x42eb50` — menu event handler** that stores selector 3 after the
  Zeitfahren click (MCR-10 start-grid evidence). It is a 1,204-byte gap range
  and is also absent from the function manager.

These two are investigated routines that the inventory would miss if only the
recognized function list were consulted. That is why the reconciliation layer
tracks evidence-only addresses separately.

Largest code gaps with function-like prologues:

| Range | Bytes | First instruction |
| --- | ---: | --- |
| `0x4489b0..0x44978c` | 3,549 | `SUB ESP,0x104` |
| `0x446c00..0x44726f` | 1,648 | `SUB ESP,0x40` |
| `0x449a60..0x44a0c3` | 1,636 | `SUB ESP,0xc` |
| `0x4447d0..0x444d26` | 1,367 | `SUB ESP,0x1bc` |
| `0x426050..0x42658f` | 1,344 | WndProc, `SUB ESP,0x48` |
| `0x42eb50..0x42f003` | 1,204 | menu event handler, `PUSH -0x1` |
| `0x402760..0x402bd5` | 1,142 | `SUB ESP,0x8` |

**Important limitation:** "complete" in this report means complete relative to
the functions recognized by this Ghidra snapshot. It does not mean every
function in the executable has been discovered. At least two evidence-confirmed
routines are outside the recognized set, and 45 prologue ranges are
unconfirmed candidates.

## Reconciliation with existing knowledge

The manually curated [FUNCTION_MAP.md](FUNCTION_MAP.md) is preserved as the
index of investigated routines; it was not expanded with automatically
generated entries. A separate machine-readable layer
([reconciliation.json](../analysis/inventory/reconciliation.json)) links its
rows to the inventory.

| Reconciliation result | Count | Detail |
| --- | ---: | --- |
| FUNCTION_MAP rows | 139 | Seven-column table rows |
| Unique row addresses | 143 | Some rows cover multiple functions |
| Row addresses resolved exactly to a recognized function | 143 | 100% of row addresses |
| Linked recognized functions | 143 | One function per address; duplicates below |
| Addresses contained in a larger Ghidra function | 0 row addresses | 2 additional prose-only addresses are contained |
| Row addresses outside recognized functions | 0 | — |
| Duplicate addresses | 5 | Two identical-status, three status conflicts |
| Addresses mentioned only in map prose | 27 | 24 exact, 2 contained, 1 outside |
| Evidence-note addresses without a map row | 6 | WndProc, menu handler, 3 UI-metric addresses, 1 gap candidate |
| Unique `FUN_` addresses in evidence notes | 342 | 332 exact, 5 contained in a larger function, 5 in code gaps, 0 stale/missing |
| Native source/test path references | 59 | All 59 paths exist; 24 are shared by multiple original functions (many-to-one, recorded separately) |

### Evidence-note references

Every `FUN_<address>` mention in `analysis/evidence/*.md` and `formats/*.md`
is resolved against the snapshot: **342 unique addresses, 332 exact entries,
5 contained in a larger recognized function, 5 inside code gaps, and 0
unresolved**. The five gap references are `0x41b490`, `0x4272e0`, `0x427d40`,
`0x42e000` and `0x42eb50`; they are investigated routines that the function
manager does not recognize. The audit fails if a future note introduces a
`FUN_` address that resolves to none of those classes.

### Addresses mentioned only in prose

The map's narrative sometimes names a routine that is not a row entry. These
resolve as follows:

- **`0x401a80` is contained in `FUN_004017b0`** (the Ghidra function spans
  `0x4017b0..0x401bb6`).
- **`0x41fc50` is contained in `FUN_0041fbf0`** (the Ghidra function spans
  `0x41fbf0..0x41fcde`).
- **`0x4029ae` is outside every recognized function**, inside the gap
  `0x402760..0x402bd5`.
- The other 24 prose addresses match an existing function entry exactly. No
obsolete row address was found: every row address resolves to a recognized
function, a containing body, or a code gap. The audit fails if a new row or
evidence reference resolves to none of those classes.

This is evidence that at least three original routines were merged or missed
by the analysis snapshot. It does not change the 1,359 recognized count; it
marks where future re-analysis should refine the snapshot.

### Duplicate rows

Five addresses appear in more than one curated row because a routine
participates in two subsystems. Three rows disagree on status:

| Address | Statuses | Review note |
| --- | --- | --- |
| `0x407ce0` | `ANALYZED`, `PARTIALLY_IMPLEMENTED` | Two roles (vehicle resource lookup and physics initialization). The strongest status was applied; the later physics row is the more complete account. |
| `0x413320` | `ANALYZED`, `IMPLEMENTED` | Two interpretations (runtime descriptor collection vs. particle-pool slot collection). Requires manual review; the strongest status was applied. |
| `0x4142e0` | `PARTIALLY_IMPLEMENTED`, `ANALYZED` | Same textured scanline routine in two contexts; the partial implementation is the stronger account. |

The other two duplicates (`0x41ac40`, `0x41dd00`) have identical statuses.

### Evidence-contradiction boundary

`FUN_0044fdf0` is described in the FUNCTION_MAP as the profile-buffer
initializer, while startup evidence calls it from the CRT entry with a
`ret 0x10` calling convention and a `0x197c4`-byte stack frame. The audit treats
it as the process `WinMain` whose startup path also hosts profile
initialization. This is not a proven contradiction; it is a naming/role
ambiguity to resolve in a future evidence pass.

## Coverage and preservation

The independent audit dimensions, denominators, evidence boundaries and
per-category breakdowns are in [PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md).
The machine-readable numbers are in
[coverage.json](../analysis/inventory/coverage.json). The generated summary is
[COVERAGE-SUMMARY.md](../analysis/inventory/COVERAGE-SUMMARY.md).

Key points:

- **Binary understanding** is not implementation and not fidelity. 155
  functions are analyzed and 1 is identified in existing evidence; 633 are uninvestigated;
  570 are not applicable (imports, thunks, and compiler runtime).
- **Implementation** is independent: 19 implemented, 77 partial, 10 replaced,
  683 not implemented, and 570 not applicable over the whole executable.
- **Fidelity** is independent: 54 bounded, 7 indirect, 13 runtime
  observational, 2 known divergence, 713 not compared, and 570 not applicable.
- The **race-path denominator is separate**: 61 functions across 9 stages, of
  which 35 are verified for the stated scopes. It is not a whole-executable
  percentage and does not promote every function in a passing scenario.

## Race-path map

[RACE-PATH-MAP.md](RACE-PATH-MAP.md) traces the single-player path from process
startup through setup, countdown, input, per-tick physics/contact/collision,
camera, scene composition, HUD and audio. It distinguishes observed runtime
paths from static candidates and lists unresolved branches and deviations per
stage.

## Validation performed

- Exported twice; all six files byte-identical.
- `FunctionManager.getFunctionCount()` = record count = 1,359.
- Internal + external = 1,359; category counts = 1,359; preservation entries =
  1,359; VA − image base = RVA for every internal function.
- All call-graph endpoints exist in the inventory.
- Reconciliation address accounting is exact and the four resolution classes
  are disjoint.
- The three conflicting FUNCTION_MAP implementation statuses have explicit
  adjudications; a conflict without one fails validation, and an adjudication
  cannot exceed the strongest curated row.
- Every committed generated artifact is byte-identical to a fresh
  recomputation from the inventory, FUNCTION_MAP and manual review; the model
  records SHA-256 digests of those curated inputs, so any edit invalidates it
  until regeneration. Missing, hand-edited or outdated artifacts fail
  `--check` with the first difference.
- Representative evidence checks: 26 checks covering MCR-07 tile routines,
  MCR-08 renderer routines, MCR-09 input/update routines, MCR-10
  physics/lifecycle routines, imports, thunks, CRT samples, one unclassified
  function and the two evidence-only discovery gaps. All pass.
- Synthetic-fixture tests cover the map parser (including malformed rows with
  embedded pipes), classification totals, merged/unrecognized addresses,
  precedence, denominators, fidelity bands, status adjudication, stale-artifact
  detection and validation failures.
- `python3 analysis/scripts/check_docs.py` and the repository test presets are
  run before the PR.

## Limitations and claims not made

- The inventory is subset-complete relative to one Ghidra analysis snapshot,
  not a proof of complete function discovery.
- Classification of the 413 medium-confidence game functions rests on region
  and direct-call reachability, not on per-function behavior.
- The 169 unclassified functions remain visible in whole-executable
  percentages; they are not silently assigned to game logic.
- Subsystem tags overlap and can include incidental text mentions.
- Strong fidelity claims are limited to the scopes in
  [COMPARISON.md](COMPARISON.md) and [PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md).
- The 438 unresolved indirect transfers are not resolved by this milestone;
  they are exported with their sites for future work.
- No global 1:1 preservation claim is made.

## Next investigations

The prioritized shortlist is in
[PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md#prioritized-shortlist-for-mcr-11).
The highest-value inventory-specific follow-ups are:

1. Resolve the `0x426050` (WndProc) and `0x42eb50` (menu event) discovery gaps,
   and decide whether to create functions for the 45 prologue candidates in a
   future analysis snapshot.
2. Review the three status-conflicting duplicate rows, especially `0x413320`.
3. Investigate the 184 game-region functions not reachable through direct
   `WinMain` edges: 169 are unclassified, 11 are platform wrappers, 3 are
   linker thunks and 1 is a mapped game routine. The largest unclassified
   bodies are `FUN_0044aae0` (3,608 bytes) and `FUN_00427300` (2,099 bytes).
4. Trace the 438 indirect call sites to identify vtable/function-pointer
   targets that static direct-call analysis cannot see.
