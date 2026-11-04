---
title: "Fidelity Verification Methodology"
summary: "Defines five levels of evidence for comparing the reconstruction with the original Asphalt Duell, what each status word proves, and the current MCR-06 vehicle and MCR-07 course fidelity boundaries. Consult it before claiming that anything matches the original."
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

- **Level 1:** canonical EXE and DAT hashes are pinned. The hash-gated asset
  tests and the canonical validation scripts check the DAT hash before reading
  it. The viewer checks only the executable hash, and only for the wheel-cap
  region.
- **Level 2:** 104 supported vehicle resources (8 model rows × 13 variants)
  parse and prepare. The schema-9 matrix, the current authoritative
  per-resource report, shows 104/104 `PASS` for each native pipeline stage
  (geometry, texture decoding, pixel-format conversion, UV addressing, material
  binding, texture application, component-group metadata, wheel assembly, cap
  UV/material, GPU draw, visible geometry, integer scanline and mode-2 viewport
  helper). The mode-2 helper uses viewer-centered offsets. A `PASS` means the
  stage ran; it is not a comparison with original output.
- **Level 3/5, limited samples:** isolated picker captures bind all eight rows
  to variant 8 indexed buffers. Eight near-time started-race pairs compare live
  mode-1 surfaces with screenshots: 9,381 of 12,570 fully covered pixels match
  exactly, and every compared pixel is within one RGB channel level after the
  observed horizontal RGB565 resolve (a tolerance-bounded result). These are
  original game buffers, not the native viewer, and they are not frame-locked.
  Live visibility grids byte-match DAT resources 0, 1 and 2 for the three tested
  courses, and sampled `FUN_0044c0c0` row outputs replay against the selected
  grids (pointer-contiguous rows only).
- **Reference environment:** the original-game observations come from isolated
  headless Wine/Xvfb runs at 640×480×16. One such run reports RGB565 masks
  `f800/07e0/001f`. This environment is the observation boundary; it is not an
  implementation difference.

Not established:

- Complete frame-matched original-image comparison of the native viewer:
  every row is `NOT_COMPARED`.
- Course visibility mask application in the viewer: `NOT_APPLIED`.
- Runtime renderer/material binding details: the submitted DAT-to-pixel
  pointer, picker vertex-buffer lifecycle, runtime picker offsets, native
  lighting, live wheel-angle values, other display formats.
- Meaning of the visibility row codes (including code 1), and whether the
  replayed row runs change displayed pixels.
- Level 4 (persistence): not attempted.

The resulting claim: the viewer is an evidence-based reconstruction with
verified resource and formula fragments, not a pixel-equivalent renderer.

## Current baseline: MCR-07 course-world boundary

Established for the course-world viewer:

- **Level 1:** the canonical executable and archive hashes were verified for
  this investigation. The viewer itself does not hash the DAT; see D-03 in
  [DEVIATIONS.md](DEVIATIONS.md).
- **Level 2, three resources:** resources 0, 1, and 2 from the pinned DAT
  decode as 64×64 float grids plus bounded vertex and face arrays. Synthetic
  boundary/error cases exercise the portable parser and render-data builder.
  The loader layout is supported by x86 instructions, and runtime course IDs
  0–2 correlate with the existing live-grid observations. This is not a
  byte-for-byte comparison of the original process's height/triangle object.
- The viewer produces a plausible spatial visualization directly from those
  decoded resource samples and source triangle indices, with interactive
  camera controls. This is a visible, data-derived result; the colors and
  lighting are diagnostic.

Not established:

- **Level 3:** exact height interpolation, conversion behavior in
  `FUN_00451f30`, face-cell lookup results, and course-object initialization
  side effects are not compared with captured original values.
- **Level 5:** no frame-matched scene, material, texture, camera, movement,
  terrain, or triangle comparison with the original renderer exists.
- Whether the triangle records are visible road surfaces, query/collision
  geometry, or one of several world layers; original scenery, materials,
  visibility-mask effects, and complete environment submission.

The resulting claim: MCR-07 provides a portable decoder and an explorable
spatial reconstruction tied to original course data. It does not yet establish
the original course drawing path or visual equivalence.
