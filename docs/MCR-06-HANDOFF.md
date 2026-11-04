---
title: "MCR-06 Milestone Handoff"
summary: "Verified MCR-06 result, what the original-build evidence establishes, viewer implementation, status meanings and deferred fidelity work. Historical record; the current project handoff is docs/HANDOFF.md."
category: handoff
status: historical
tags:
  - mcr-06
  - vehicles
  - handoff
---

# MCR-06 handoff

## Milestone result

MCR-06 delivers an evidence-supported native vehicle-appearance viewer for
the hash-pinned Asphalt Duell build. It covers the 8 model rows and 13 DAT
variants (104 resources) and preserves the viewer's wireframe, texture-atlas,
grayscale-index, raw-palette, and wheel-pose diagnostics. This milestone does
not claim a playable game or pixel-perfect reproduction of the original.

Canonical inputs:

- `AsphaltDuell.exe`: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat`: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

The evidence-bound implementation and current validation are summarized here;
the longer reports retain the per-run history, hashes, RVAs, and raw-evidence
references.

## What the original-build evidence establishes

- The DAT vehicle table maps 8 model rows × 13 variants to resources. In the
  isolated picker, runtime row `+0x1820` follows the displayed row and all
  eight sampled renderers' indexed texture buffers match that row's variant 8.
  This is direct selection evidence for those captures; other runtime variant
  choices are not claimed.
- `FUN_00417ae0` (RVA `0x17ae0`) loads source vertices, 32-byte face records,
  palettes, indexed textures, and trailing per-face group bytes. The textured
  path uses a signed face selector, packed U/V corners, `FUN_004142e0`
  (RVA `0x142e0`), and the 32-level palette ramp in `FUN_004153d0`
  (RVA `0x153d0`). The observed address rule uses U/256 and V/64 texel units.
- One isolated 640×480×16 Wine run reports RGB565 masks `f800/07e0/001f`.
  `FUN_00414d00` (RVA `0x14d00`) has a traced 2×2 picker resolve and a
  one-axis packed-pair branch. These results are bound to the pinned build and
  observed display mode; other original-game display formats are unverified.
- The mode-1 loader generates four wheel groups with 64 vertices and 52
  faces. `FUN_00415ec0` writes the cap UVs and selects an executable-owned
  64×16 indexed texture at file offset 397432. The viewer reads that region
  only after checking the EXE hash. Steering and spin consumers are traced,
  but live angle values are not sampled by the viewer.
- In started-race samples, rows 0–7 select variant 8. Their live source XYZ
  sequences match the corresponding DAT geometry under row-specific
  translations, and the generated 64-vertex suffix matches the wheel profile
  within one coordinate unit. Across eight near-time mode-1 surface/screenshot
  comparisons, 9,381 of 12,570 fully covered pixels match exactly; every
  compared pixel is within one RGB channel level after the observed RGB565
  horizontal resolve. These are runtime-game-buffer comparisons, not tests of
  the native viewer, and the samples are not frame-locked.
- For the three tested courses, runtime owner field `+0x414b0` selects resource
  IDs 0, 1, and 2. The live visibility grids byte-match DAT 0/1/2, and sampled
  `FUN_0044c0c0` output rows replay against the selected grids. This resolves
  the tested resource selection and output correspondence. Native flag
  semantics and their effect on drawn pixels remain unknown.

The source hash, evidence IDs, callsites, run IDs, and limitations are in the
[appearance evidence report](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md)
and the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md).

## What the native viewer implements

The portable C++20 render-data library prepares bounded DAT meshes, indexed
materials, native pixel-format helpers, wheel geometry, the fixed-point picker
vertex transform, an integer edge/span and UV walker, and visibility-grid
row-run expansion. SDL3/OpenGL stays in the viewer renderer. Its standard GPU
path draws per-face indexed textures and the supported wheel assembly; the
optional CPU scanline path uses the reconstructed edge/span and RGB565
resolve helpers before uploading a frame to OpenGL.

For the wheel cap, the viewer binds the embedded palette and indexed samples as
a separate material layer. Body and wheel pose controls preserve the diagnostic
modes. The viewer does not read live game memory or execute the original game.

## How to interpret validation statuses

`PASS` in the 104-resource report means the named native preparation or render
stage executed successfully for that resource. In particular,
`native_viewport_clipping_pass` means the mode-2 helper applied the viewer's
centered offsets and returned positive clipped bounds; those offsets are not
captured runtime values. A pipeline pass does not prove original-renderer
parity.

The schema-9 matrix reports 104/104 passes for geometry, texture decoding,
pixel-format conversion, UV addressing, material binding, texture application,
component-group metadata, wheel assembly/UV/material, GPU draw, visible
geometry, integer scanline rendering, and the mode-2 viewport helper. Every
row's original-image comparison remains `NOT_COMPARED`; the viewer's course
visibility application remains `NOT_APPLIED`.

## Build and reproduce

With the canonical files at the ignored default paths:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure

cmake --preset core
cmake --build --preset core --parallel 4
ctest --preset core --output-on-failure
```

The dev suite includes `mcr06-canonical-appearance-validation`. It checks the
canonical hashes, exercises all 104 resources with the integer scanline path
under software OpenGL/Xvfb, and verifies the structured stage report. The
core preset builds without SDL3/OpenGL. If local canonical assets are absent,
the asset-dependent checks skip with code 77.

For an interactive native viewer, see the
[viewer guide](MCR-05-NATIVE-VEHICLE-VIEWER.md). The detailed asset-validation
commands, isolated-runtime safety constraints, and protected-CI limits are in
the [validation guide](MCR-06-APPEARANCE-VALIDATION.md).

## Remaining work for a later milestone

These are documented fidelity gaps, not hidden MCR-06 pipeline failures:

1. Compare the native viewer against frame-matched original images, including
   exact picker projection, lighting, quad coverage, and final pixels.
2. Apply runtime course row masks in the viewer after the native flag and
   suppression semantics are established.
3. Resolve the picker vertex-buffer lifecycle discrepancy and compare complete
   live face/corner/UV data, not only the verified race samples.
4. Attribute the observed DirectDraw/root pixel to its exact presentation
   source and characterize any additional native pixel formats.
5. Sample live wheel-angle inputs and verify their nonzero-angle projection.
6. Provision the protected canonical-asset path if the project needs remote
   asset-backed CI. The workflow is on `main` (PR #8, `a9e11c5`), but the
   `original-asset-validation` environment, a dedicated `mcr-private-assets`
   runner and branch protection are not configured (checked 2026-11-03).

MCR-07 has not started. The research log preserves the dated investigation
chronology; the [roadmap](ROADMAP.md) marks MCR-06 complete and lists only
deferred work.

## Review and merge state

**Current state (checked 2026-11-03): merged.** PR #8 was squash-merged into
`main` as `a9e11c525bfd331157e83cf1b081a2d03940f5d2` at 2026-11-03T15:18:00Z.
Its timeline shows that it was Draft during the review recorded below, was
marked ready for review at 15:07:19Z, returned to Draft at 15:12:18Z, was
marked ready again at 15:16:15Z, and was merged at 15:18:00Z. Its public
`linux` check runs started at 15:11:57Z and 15:16:30Z and completed with
`SUCCESS`; they were not skipped.

Remote infrastructure, checked read-only with `gh` on 2026-11-03:

- `.github/workflows/mcr06-protected-assets.yml` is on `main` and `active`.
- No repository environments are configured, so `original-asset-validation`
  does not exist and has no reviewers.
- The repository has zero self-hosted runners, so none carries the
  `mcr-private-assets` label.
- `main` has no branch protection and no rulesets.
- `gh run list --workflow mcr06-protected-assets.yml` returns no runs.

No protected remote 104-resource result therefore exists. The public `linux`
check does not verify the canonical-asset path.

**Historical pre-merge record (superseded by the merge above; kept verbatim as
written at review time):** **Technical recommendation: READY FOR REVIEW.** The
local canonical dev/core builds and suites pass, the 104-resource pipeline runs
on the pinned inputs, and the remaining differences above are documented
research gaps. PR #8 is kept Draft as instructed and has not been merged. GitHub
currently skips the public `linux` job for this Draft PR. The protected workflow
is on the feature branch only; current repository settings have no main branch
protection, environment, or self-hosted runner, so no remote protected result
exists.
