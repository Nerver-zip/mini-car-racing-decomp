---
title: "Fidelity Verification Methodology"
summary: "Defines five levels of evidence for comparing the reconstruction with the original Asphalt Duell, what each status word proves, and the current MCR-06 fidelity boundary. Consult it before claiming that anything matches the original."
category: methodology
status: current
tags:
  - fidelity
  - verification
  - comparison
---

# Fidelity verification methodology

Four different statements are easy to conflate. Keep them apart in code
comments, evidence notes and PR text:

1. a **test passes**;
2. a feature is **implemented**;
3. a subsystem produces a **plausible** result;
4. a subsystem **matches the original**.

Only (4), established at the level stated, justifies a fidelity claim.

## Verification levels

Claim the highest level actually reached, name the cases compared, and say
what was not compared.

| Level | Name | Question answered | Typical evidence |
| --- | --- | --- | --- |
| 1 | Artifact identity | Are we looking at the supported build? | SHA-256 of `AsphaltDuell.exe`, `datfile.dat`; see [artifact inventory](../analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md). |
| 2 | Format equivalence | Do parsers read the binary layouts correctly? | Bounds checks, field interpretation, round-trips, synthetic and canonical-asset tests against [format specs](../formats/README.md). |
| 3 | Behavioral equivalence | Do recovered formulas and state transitions give the original's numbers? | Fixed-point/rounding vectors, state-machine replays, deterministic outputs compared with traced original values. |
| 4 | Persistence equivalence | Do serialized files/state match? | Byte or field comparison of saves/config written by the original. No such comparison exists yet. |
| 5 | Observational equivalence | Does runtime behavior match under controlled inputs? | Frame/pixel, silhouette, texture/material, timing, movement, collision, state-transition comparison against isolated original runs. |

Level 3 does not imply level 5: correct helpers can still be fed wrong state
by their caller. See the orchestration rules in
[WORKFLOW.md](WORKFLOW.md#low-level-reconstruction-rules).

## Status words

The MCR-06 vocabulary is reused unchanged. Historical results are not
redefined.

| Status | What it proves | What it does not prove |
| --- | --- | --- |
| `PASS` | The named check executed and met its stated criterion for that input. | Original-renderer parity, unless the check itself is a comparison with original data. A pipeline `PASS` only says the stage ran. |
| `FAIL` | The criterion was not met. | Which side is wrong; investigate before changing either. |
| `NOT_COMPARED` | No comparison with original data was made. | Nothing about equivalence in either direction. |
| `NOT_APPLIED` | The reconstructed behavior is not applied by the viewer/implementation. | That the behavior is unimportant; it is a known gap. |
| `UNVERIFIED` | Claim rests on inference or on a single unreproduced observation. | — |

## Tolerances

A tolerance is allowed only when it is stated with its justification, for
example: "within one RGB channel level after the observed RGB565 horizontal
resolve" or "within one coordinate unit" (generated wheel vertices). State
which comparison used it. Do not describe a tolerance-bounded result as exact,
or a visually similar result as pixel-equivalent. Frame-unlocked samples
(captures not synchronized to a frame) bound only what they sampled.

## Recording a comparison

Put the method, inputs, binary hashes, run identity and result in an
`analysis/evidence/` note ([TEMPLATE.md](../analysis/evidence/TEMPLATE.md)).
Update the row in [FUNCTION_MAP.md](FUNCTION_MAP.md) and any
[deviation](DEVIATIONS.md) the comparison reveals. Report divergences; do not
hide them.

## Current baseline: MCR-06 fidelity boundary

Established (see [MCR-06 handoff](MCR-06-HANDOFF.md) and the
[stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md)):

- **Level 1:** canonical EXE and DAT hashes are pinned and checked by the
  asset-dependent tests.
- **Level 2:** 104 supported vehicle resources (8 model rows × 13 variants)
  parse and prepare; the schema-9 matrix reports 104/104 `PASS` for the
  native pipeline stages (geometry, texture decoding, pixel-format conversion,
  UV addressing, material binding, wheel assembly, GPU draw, integer scanline,
  mode-2 viewport helper).
- **Level 3/5, limited samples:** isolated picker captures bind all eight rows
  to variant 8 indexed buffers; started-race samples compare live mode-1
  surfaces with near-time screenshots (9,381 of 12,570 fully covered pixels
  exact, all within one RGB channel level) — original game buffers, not the
  native viewer; visibility grids byte-match DAT resources 0/1/2 for the three
  tested courses.

Not established:

- Complete frame-matched original-image comparison of the native viewer:
  every row is `NOT_COMPARED`.
- Course visibility mask application in the viewer: `NOT_APPLIED`.
- Runtime renderer/material binding details: the submitted DAT-to-pixel
  pointer, picker vertex-buffer lifecycle, runtime picker offsets, native
  lighting, live wheel-angle values, other display formats.
- Level 4 (persistence): not attempted.

The resulting claim: the viewer is an evidence-based reconstruction with
verified resource and formula fragments, not a pixel-equivalent renderer.
