---
title: "Preservation and Fidelity Audit"
summary: "Independent binary-understanding, implementation and fidelity metrics for the pinned Asphalt Duell executable, with explicit denominators, evidence boundaries, known divergences and a prioritized MCR-11 shortlist."
category: tracking
status: current
tags:
  - preservation
  - fidelity
  - coverage
  - audit
  - mcr-11
---

# Preservation and fidelity audit

The numerical tables below are a historical MCR-11 snapshot. For current counts and fidelity classifications, use the regenerated [coverage summary](../analysis/inventory/COVERAGE-SUMMARY.md) and machine-readable audit.

This audit answers a narrower and more defensible question than "how much of
the game is decompiled": for every function recognized by the pinned Ghidra
snapshot, what is known about it, what is implemented, and what has actually
been compared with the original? The three dimensions are kept independent.
"Complete" means complete relative to that snapshot, not the true binary
function surface.

The inventory itself is in [EXECUTABLE-INVENTORY.md](EXECUTABLE-INVENTORY.md).
The machine-readable audit is
[analysis/inventory/preservation.json](../analysis/inventory/preservation.json)
and the aggregates are in
[analysis/inventory/coverage.json](../analysis/inventory/coverage.json). The
generated digest is
[analysis/inventory/COVERAGE-SUMMARY.md](../analysis/inventory/COVERAGE-SUMMARY.md).

**No global 1:1 preservation is claimed.** The recognized function set is not
the same as the set of original functions (see
[recognition gaps](EXECUTABLE-INVENTORY.md#recognition-gaps)), and a passing
test, a compilable C++ file, and original behavioral equivalence are different
claims.

## Vocabulary

The dimensions were refined from the goal's proposal to keep existing
repository vocabulary compatible with [COMPARISON.md](COMPARISON.md).

### Binary understanding

| Value | Meaning |
| --- | --- |
| `uninvestigated` | No evidence note or curated row; the function is known only as an address. |
| `identified` | Rough role seen in evidence, behavior not worked out. |
| `analyzed` | Behavior (partly) documented in an evidence report. |
| `unresolved` | Role or semantics is an open question with recorded investigation. |
| `not_applicable` | Import, import thunk, or compiler runtime supplied by the host platform. |

### Implementation

| Value | Meaning |
| --- | --- |
| `not_implemented` | No native behavior reproduces the routine. |
| `partial` | Native code reproduces some documented behavior; the remainder is known and listed in the evidence or FUNCTION_MAP limitations. |
| `implemented` | Native code reproduces all documented behavior of the routine for the recorded scope. |
| `replaced` | Intentionally replaced by portable platform functionality (D-01/D-02); the original API behavior is not reproduced literally. |
| `outside_scope` | Deliberately excluded from the current reconstruction scope. |
| `not_applicable` | Import, thunk, or compiler runtime. |

No function is marked `outside_scope` in this pass. Menus, audio and networking
remain in the executable inventory but are not part of the single-player race
path denominator; marking them out of scope would hide that distinction.

### Fidelity

| Value | Meaning |
| --- | --- |
| `not_compared` | No comparison with original data beyond reading the binary or passing tests. |
| `verified_bounded` | Specific bounded cases compared with traced/captured original values (COMPARISON level 3 or a bounded level 5). |
| `verified_indirect` | Aggregate or indirect original captures exercise the routine; no direct per-output comparison. |
| `strong_equivalence` | Original instructions, state initialization, call order and arithmetic establish instruction/dataflow equivalence for the whole routine. |
| `runtime_observational` | Official differential scenarios match for stated scenarios; untested branches may remain. |
| `known_divergence` | A known, bounded mismatch exists and is recorded; the row is not counted as verified. |
| `not_applicable` | Import, thunk, or compiler runtime. |

`strong_equivalence` is deliberately **0**: several routines are
instruction-verified for the reconstructed path, but none has a complete
whole-routine instruction/dataflow proof including every branch. Claiming
otherwise would overstate the evidence.

### Fidelity evidence bands

The aggregate `verified_any` column is useful for compatibility, but it is a
union and is easy to read as "behaviorally equivalent". The audit therefore
also exposes four disjoint bands and states the union explicitly:

| Band | Values | Meaning |
| --- | --- | --- |
| `direct_bounded_or_runtime` | `verified_bounded`, `runtime_observational` | Direct bounded or runtime observational comparison exists. |
| `indirect_only` | `verified_indirect` | Only aggregate/indirect original evidence supports the routine. |
| `strong_equivalence` | `strong_equivalence` | Whole-routine instruction/dataflow argument exists (currently none). |
| `known_divergence` | `known_divergence` | A recorded mismatch exists; excluded from every verification band. |
| `verified_any` | union of the first three bands | Aggregate evidence indicator, **not** a claim of whole-routine behavioral equivalence. |

`verified_any = direct_bounded_or_runtime + indirect_only +
strong_equivalence`. The bands use the same denominator as the scope they are
reported in; a function belongs to exactly one fidelity value and therefore to
at most one of the first four bands.

## Counting rules

- A **function record** is one row in the Ghidra `FunctionManager`, including
  external imports and thunks. Records are not merged into source-level
  functions.
- Primary categories are mutually exclusive and sum to 1,359.
- Subsystem tags may overlap and are excluded from primary totals.
- A FUNCTION_MAP row can cover multiple functions; the row's status is applied
  to each linked function, and conflicting rows are flagged.
- Manual overrides take precedence over FUNCTION_MAP rows, which take
  precedence over automated rules.
- Imports, import thunks and compiler runtime are `not_applicable` in all three
  dimensions unless a curated row explicitly covers one (the `__ftol` CRT
  helper is the single exception).
- A function can be `partial` and `verified_bounded`; that means the tested
  paths match while untested branches remain. It is not `implemented`.
- A function with `known_divergence` is not counted in `verified_any`, even if
  another part of its output matches.
- `verified_any` is the union of the direct, indirect-only and
  strong-equivalence bands. It never means whole-routine or whole-game
  behavioral equivalence.
- A FUNCTION_MAP status conflict is never resolved by automatically choosing
  the most optimistic row. It must have a `status_adjudications` entry; without
  one, validation fails. An adjudication cannot be stronger than every curated
  row, and an unresolved conflict must use the weakest observed status.

## Denominators

| Scope | Definition | Count |
| --- | --- | ---: |
| Whole executable | Every Ghidra function record | 1,359 |
| Internal functions | `.text` functions only | 1,259 |
| Application functions | `game_logic` + `platform_integration` | 638 |
| Game-logic functions | `game_logic` only | 576 |
| FUNCTION_MAP-linked | Recognized functions linked to a curated row | 236 |
| Race-path functions | Curated functions in the nine race stages | 61 |

Whole-executable percentages include the 150 unclassified functions and the
570 not-applicable import/runtime records. They are intentionally conservative.

## Overall results

| Scope | Denominator | Investigated | Implemented (any) | Verified (any) |
| --- | ---: | ---: | ---: | ---: |
| Whole executable | 1,359 | 247 (18.2%) | 207 (15.2%) | 126 (9.3%) |
| Internal functions | 1,259 | 247 (19.6%) | 207 (16.4%) | 126 (10.0%) |
| Application functions | 638 | 246 (38.6%) | 206 (32.3%) | 125 (19.6%) |
| Game-logic functions | 576 | 224 (38.9%) | 189 (32.8%) | 122 (21.2%) |
| FUNCTION_MAP-linked | 236 | 236 (100%) | 198 (83.9%) | 123 (52.1%) |
| Race-path functions | 61 | 61 (100%) | 47 (77.0%) | 38 (62.3%) |

The same denominators split into evidence bands:

| Scope | Denominator | Direct (bounded/runtime) | Indirect only | Strong eq. | Known divergence | Verified (any) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Whole executable | 1,359 | 122 (9.0%) | 4 (0.3%) | 0 (0.0%) | 3 (0.2%) | 126 (9.3%) |
| Internal functions | 1,259 | 122 (9.7%) | 4 (0.3%) | 0 (0.0%) | 3 (0.2%) | 126 (10.0%) |
| Application functions | 638 | 121 (19.0%) | 4 (0.6%) | 0 (0.0%) | 3 (0.5%) | 125 (19.6%) |
| Game-logic functions | 576 | 118 (20.5%) | 4 (0.7%) | 0 (0.0%) | 3 (0.5%) | 122 (21.2%) |
| FUNCTION_MAP-linked | 236 | 120 (50.8%) | 3 (1.3%) | 0 (0.0%) | 3 (1.3%) | 123 (52.1%) |
| Race-path functions | 61 | 37 (60.7%) | 1 (1.6%) | 0 (0.0%) | 2 (3.3%) | 38 (62.3%) |

The jump from 9.3% whole-executable verification to 62.3% race-path
verification is not a contradiction: the race path is a small, deliberately
selected denominator that excludes unclassified functions, imports, compiler
runtime and unreached code. It must never be quoted as whole-game coverage.

## Independent dimension totals

### Whole executable (n = 1,359)

| Dimension | Values |
| --- | --- |
| Binary understanding | analyzed 246, identified 1, uninvestigated 542, not applicable 570 |
| Implementation | implemented 34, partial 163, replaced 10, not implemented 582, not applicable 570 |
| Fidelity | runtime observational 14, verified bounded 108, verified indirect 4, known divergence 3, not compared 660, not applicable 570 |

### Application functions (n = 638)

| Dimension | Values |
| --- | --- |
| Binary understanding | analyzed 245, identified 1, uninvestigated 392 |
| Implementation | implemented 34, partial 162, replaced 10, not implemented 432 |
| Fidelity | runtime observational 14, verified bounded 107, verified indirect 4, known divergence 3, not compared 510 |

### FUNCTION_MAP-linked functions (n = 236)

| Dimension | Values |
| --- | --- |
| Binary understanding | analyzed 236 |
| Implementation | implemented 34, partial 160, replaced 4, not implemented 38 |
| Fidelity | runtime observational 14, verified bounded 106, verified indirect 3, known divergence 3, not compared 110 |

### Race-path functions (n = 61)

| Dimension | Values |
| --- | --- |
| Binary understanding | analyzed 60, identified 1 |
| Implementation | implemented 9, partial 37, replaced 1, not implemented 14 |
| Fidelity | runtime observational 9, verified bounded 28, verified indirect 1, known divergence 2, not compared 21 |

All 61 race-path functions have a curated understanding value (60 analyzed,
1 identified). The identified entry is the countdown lamp path whose renderer
is not reconstructed; it is not a physics or rendering success claim.

## Category breakdown

| Category | Functions | Understood | Implemented (any) | Verified (any) |
| --- | ---: | ---: | ---: | ---: |
| `game_logic` | 576 | 224 | 189 | 122 |
| `platform_integration` | 62 | 22 | 17 | 3 |
| `compiler_runtime` | 464 | 1 | 1 | 1 |
| `external_import` | 100 | 0 (N/A) | 0 (N/A) | 0 (N/A) |
| `import_thunk` | 7 | 0 (N/A) | 0 (N/A) | 0 (N/A) |
| `third_party_library` | 0 | 0 | 0 | 0 |
| `unclassified` | 150 | 0 | 0 | 0 |

The single analyzed/implemented/verified compiler-runtime row is `__ftol`
(`FUN_00451f30`), which is covered by the tile-renderer evidence. It is a CRT
helper, not game logic, and should not be counted as an application function.

Platform integration has 10 `replaced` rows (DirectDraw surface/display
bootstrap and DirectInput/input setup under D-01/D-02), no `implemented` row,
and 3 bounded fidelity rows. Those bounded checks do not establish behavioral
equivalence for the original DirectDraw/DirectInput platform layer.

## What "verified (any)" means for the 126 rows

`verified_any` is an aggregate over three evidence bands. Of the 126 rows, **122
are direct** (108 bounded comparisons and 14 runtime-observational scenarios),
**4 are indirect-only**, and **0 are strong whole-routine equivalence**. The 3
`known_divergence` rows are outside the aggregate.

- **14 runtime-observational rows** are the routines exercised by official
  differential captures: the movement/contact/lifecycle core and the
  smoke/dust/skid pipeline. Their scopes and residual risks are in
  [COMPARISON.md](COMPARISON.md).
- **108 verified-bounded rows** include the start-grid arithmetic, attribute
  tables, booster/damage/lifecycle formulas, tile helpers, and the
  partial vehicle/shadow projection. "Bounded" means the stated cases, not
  every branch.
- **4 verified-indirect rows** are exercised indirectly without a direct
  per-sample original output: `FUN_00409ee0` ground-triangle height,
  `FUN_0040a0a0` ground/contact update, `FUN_0044c4c0` face-candidate
  collection, and `FUN_0044cf80` heightfield sampling.
- **3 known-divergence rows** are `FUN_0040e6c0` and the D-10 shadow pair
  (`FUN_00417830`, `FUN_004138d0`). These values are excluded from
  `verified_any`.

Representative runtime-observational rows:

| Function | Scope |
| --- | --- |
| `FUN_00408590` | Course-4 ramp jump, course-10 bridge, course-27 volcanic, course-3 drift, course-8 dust |
| `FUN_00409650` | Course-0 wall hit and the barrier cases in the capture battery |
| `FUN_0040d2b0` | Course-4 jump and bridge steering latch |
| `FUN_0040b460`, `FUN_00413060`, `FUN_00413220`, `FUN_00413320` | c3 drift smoke and c8 off-road dust |
| `FUN_004399a0`, `FUN_00439b20`, `FUN_00439d10`, `FUN_0043a090`, `FUN_0043a7d0`, `FUN_0043aa10` | Ribbon/alpha/LUT compositor on c3/c8 |

## Known divergence values

| Function(s) | Divergence | Boundary |
| --- | --- | --- |
| `FUN_0040e6c0` | D-15 ghost draw order is inferred; record bytes 13 and 14 are omitted | Ghost playback is position-only and its relative draw order against the player has not been verified |
| `FUN_00417830`, `FUN_004138d0` | D-10 shadow quad extent under nonzero pitch | Apex/touchdown and the sun term match; mid-flight negative pitch differs by up to ~14 px (offset up to (19,10) px at tick 1090) |

The audit assigns `known_divergence` to these three functions. These values
are excluded from `verified_any`.

### Other residuals on verified scopes

| Function(s) | Residual | Boundary |
| --- | --- | --- |
| `FUN_00408590` | Course-24 reverse-phase drift from tick 223; c4-bounce tick-823 speed residual; c4-bounce post-death window from tick 2803 | All other retained official comparisons MATCH; these residuals remain open within the recorded verified scope |
| `FUN_0040b460` | Native skid fade uses a private LCG instead of the shared original RNG | Drift/dust emission and ribbons match; per-race skid phase differs |
| `FUN_0044bd80` | c4-bounce off-map background repetition | The blitter's row/cell decode is verified; the caller camera math is untraced |

These residuals remain documented on their rows because the corresponding
bounded verified scopes remain valid; they do not use the `known_divergence`
value in the current audit.

## Fidelity boundaries and uncertainty

- A passing CTest case is not a fidelity result. The audit counts only original
  comparisons and instruction-level evidence recorded in the repository.
- A subsystem-level differential match does not promote every function in the
  subsystem. For example, the lifecycle session passes a 3,468-tick course-0
  compare, but `FUN_0040c9f0` is only verified for that course, and the lamp
  renderer `FUN_00421170` remains unverified.
- The 344 medium-confidence game functions are attributed by region and direct
  reachability, not by behavior. Their implementation is `not_implemented`
  unless a curated row exists.
- The 150 unclassified functions are not "probably game logic" in the totals;
  they remain a separate low-confidence bucket.
- Function-discovery gaps mean the whole-executable denominator is itself an
  undercount of the true binary function surface. At least `0x426050` (WndProc)
  and `0x42eb50` (menu event) are evidence-confirmed routines outside the
  recognized set.
- 438 indirect call sites remain unresolved. They limit static reachability and
  can hide both callbacks and library entry points.
- The 62 platform functions include DirectDraw, DirectInput, DirectSound and
  dialog glue. Their `replaced` status refers to the portable platform layer,
  not to behavioral equivalence of the original API use.

## FUNCTION_MAP status conflicts

Four addresses carry two curated rows whose implementation-status cells
disagree. They are not silently resolved to the strongest value; each has an
explicit adjudication in
[`manual_review.json`](../analysis/inventory/manual_review.json) under
`status_adjudications`, reproduced in `reconciliation.json` and the generated
coverage summary. The original rows remain in FUNCTION_MAP with cross-reference
notes, so the historical descriptions are preserved.

| Address | Curated rows | Determination | Effective status |
| --- | --- | --- | --- |
| `0x00407ce0` | MCR-04 per-driver model record (`ANALYZED`); MCR-09 initialization/reset state (`PARTIALLY_IMPLEMENTED`) | Same routine, different scopes. The native side maps the static attribute table and start state but not the DAT resource-ID lookup, so the partial status is retained. | `PARTIALLY_IMPLEMENTED` |
| `0x00413320` | MCR-07 generic 12-descriptor walk (`ANALYZED`); MCR-09/MCR-10 per-wheel smoke/dust pool (`IMPLEMENTED`) | Later evidence identifies the same `0x13c`-byte slots as the smoke/dust pool. The native newest-to-oldest walk is implemented and exercised on c3/c8; the MCR-07 consumer `FUN_00424c70` is a separate unreconstructed caller. | `IMPLEMENTED` |
| `0x004142e0` | MCR-05/06 textured rasterizer (`PARTIALLY_IMPLEMENTED`); MCR-07 static scanline path (`ANALYZED`) | Same routine. The MCR-07 row records the static call path without crediting the existing native scanline implementation; the MCR-05/06 implementation scope is current. | `PARTIALLY_IMPLEMENTED` |
| `0x0043ab10` | MCR-02 loader (`ANALYZED`); MCR-05/06 HUD asset constructor (`PARTIALLY_IMPLEMENTED`) | MCR-11.1 identifies the HUD constructor and implements consumed digit/label tables; staging-buffer layout, unused banners and multiplayer fields remain open. | `PARTIALLY_IMPLEMENTED` |

Validation enforces three rules: a conflict without an adjudication is an
error; an adjudication cannot be stronger than every observed row; and an
`unresolved_conflict` must use the weakest observed status. The generator also
uses the weakest status for any conflict lacking an adjudication, so a missing
manual entry cannot inflate metrics.

## Race-path coverage

The single-player race path is mapped in [RACE-PATH-MAP.md](RACE-PATH-MAP.md):
9 stages and 61 functions, of which 38 are verified for their stated scopes.
This is a **verified gameplay-path** denominator, separate from whole-executable
and application-function coverage. It is not a claim that the original race is
fully reconstructed: 21 functions remain not compared, two known divergences
and the stage-level unresolved lists remain visible.

## Prioritized shortlist for MCR-11

Priority favors expected fidelity impact, proximity to verified runtime paths,
uncertainty, and ease of investigation—not raw caller count or body size. The
generated heuristic list in
[research_priority.json](../analysis/inventory/research_priority.json) is a
starting point; this is the curated shortlist.

| Priority | Target | Why it matters | Evidence / uncertainty | Effort |
| ---: | --- | --- | --- | --- |
| 1 | `FUN_00408590` course-24 reverse-phase drift and c4-bounce post-death window | The movement core is already runtime-verified on five scenarios; these are the remaining physics residuals closest to the verified path | Tick-823 speed residual is ~6% of the slope-force term with bit-equal inputs; post-death window is deferred destruction/respawn | Medium-hard |
| 2 | Dead-car/destruction path: `FUN_0040c840`, `FUN_0040d380`, deferred `FUN_004201b0` behavior | Explains the c4-bounce tick-2803 divergence and the missing explosion visual | Explosion renderer and sounds are unlocated; respawn logic is verified | Medium |
| 3 | `FUN_00417830` / `FUN_004138d0` D-10 shadow bounds | A bounded visual residual on an otherwise verified airborne path | Original shadow mesh/bounds path is unlocated under pitch | Medium |
| 4 | Collision completeness: `FUN_004117c0`, `FUN_00412190`, `FUN_00412ad0` | Barriers are verified, but obstacles, high speed, jump landing and height-aware cases are not | Laser edge removal has bounded capture evidence; one original Plasma direction change matches four native samples; original edge identity and other contact values remain unverified | Medium |
| 5 | Car-car collision `FUN_0040d9b0` and multi-participant behavior | Single-player grids and future AI/multiplayer depend on it; currently unmodelled | Called from `FUN_004201b0`; no original comparison | Medium |
| 6 | Checkpoint/lap generalization `FUN_0040c9f0` | The one-lap course-0 MATCH is strong but narrow; the native tests all segments rather than spatial-grid candidates | Course/lap totals beyond course 0 unverified | Easy-medium |
| 7 | HUD lamp and sprites: `FUN_00421170`, `LAP`/colon/status/banner resources | Remaining visual gap on every race frame; digits and `BZ:` are already decoded | Needs a HUD-visible original capture or renderer trace | Easy if capture available |
| 8 | Camera motion: `FUN_004215c0`, `FUN_00441740` and the driver camera path | Only the C2 numeric transform/origin is verified; continuous motion is not | No frame-locked full-image match | Medium |
| 9 | Seed and first-update state: `FUN_0041fce0`, `FUN_0040ab00` | Start pose is verified, but original seed-time contact/ground fields were not captured | Native ground/contact/grip are assumptions | Easy-medium |
| 10 | Scene arrays and static scenery: `FUN_00420e80`, `FUN_00423a20`, `FUN_00424610`, object/material path | Course background matches, but the full 3D scene is incomplete | Type-0–4 scene semantics and resource provenance unresolved | Hard |
| 11 | Tile-camera / off-map repetition: caller around `0x4216db..0x421718` | Explains the c4-bounce background repetition; blitter itself is decoded | Caller math untraced; static candidate | Easy-medium |
| 12 | Recognition gaps: WndProc `0x426050`, menu handler `0x42eb50`, largest prologue ranges | Improves the inventory itself; two confirmed routines are currently outside the function manager | Ghidra function discovery; not a gameplay-fidelity claim | Easy tooling, medium analysis |
| 13 | Largest unclassified bodies: `FUN_0044aae0` (3,608 B), `FUN_00427300` (2,099 B) | Unknown value; could be virtual methods or major subsystems | No direct WinMain path; no curated evidence | Unknown until triaged |
| 14 | Shared RNG and skid fade: `FUN_0040c280` and the skid pool | Removes the last bounded pixel-phase difference in c3/c8 | Private LCG vs shared RNG; code path known | Easy-medium |
| 15 | Audio path: `FUN_00443e10`, `FUN_00444260`, `FUN_00443050`, `FUN_00443170`, `FUN_00442d00` | Entire missing subsystem; platform glue is classified but not implemented | DirectSound evidence; no sound-ID or timing trace | Hard |

The first six items are the highest-value next investigation because they sit
on or immediately next to already verified runtime paths. Items 7, 8 and 10 are
blocked more by observation boundaries (HUD-visible captures, frame-locked
camera states, scenery resources) than by missing analysis.

## How manual judgments survive regeneration

`analysis/inventory/manual_review.json` holds all adjudications:

- classification overrides with rationale and subsystem tags;
- implementation, understanding and fidelity overrides with scope and
  evidence;
- `status_adjudications` for conflicting FUNCTION_MAP implementation statuses,
  with resolution, rationale and evidence;
- known divergences;
- evidence-only addresses and game roots;
- the curated race path.

The generator applies this file after the automated rules and the FUNCTION_MAP
links. Regenerating the Ghidra export or the audit never deletes a manual
judgment. To change a verdict, edit the manual file (with evidence) and rerun
the generator; the generated JSON is not hand-edited.

## Reproduction

```sh
bash analysis/scripts/export_mcr_inventory.sh
python3 analysis/scripts/mcr_preservation_audit.py
python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v
python3 analysis/scripts/mcr_preservation_audit.py --check
```

`--check` validates the counts, address uniqueness, VA/RVA coherence, call-graph
endpoints and reconciliation accounting **and verifies that every committed
generated artifact is byte-identical to a fresh recomputation** from the
inventory, `FUNCTION_MAP.md` and `manual_review.json`. The generated model
records SHA-256 digests of those curated inputs, so even a note-only edit
invalidates it until regeneration. It does not write
anything; a missing, hand-edited or outdated artifact fails with the first
difference and the regeneration command. The export wrapper runs the emitter
twice and rejects non-deterministic output.

## Claims explicitly not made

- No global 1:1 preservation, whole-game decompilation or complete function
  discovery.
- No implication that `implemented` means original-equivalent.
- No implication that `verified_any`, a union of bounded, indirect and
  strong-equivalence evidence, means whole-routine behavioral equivalence.
- No implication that a passing CTest or a compiling source tree is fidelity.
- No claim that the 236 FUNCTION_MAP-linked functions are the only important
  functions; absence from the map means "not investigated", not "unimportant".
- No claim that the 638 application set is complete; the 150 unclassified
  functions and the recognition gaps remain.
- No whole-game percentage derived from the race-path denominator.
