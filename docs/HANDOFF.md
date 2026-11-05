---
title: "Project Handoff"
summary: "Compact current-state handoff: last integrated milestone, verified capabilities, open questions, next milestone, reproduction commands and environment limits. Read this first when resuming work; it replaces, not extends, the research log."
category: handoff
status: current
tags:
  - handoff
  - current-state
  - agents
---

# Project handoff

Last updated after: **MCR-07**, currently under review in
[Draft PR #10](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/10).

## Maintenance contract

- Update this file when a material milestone lands or the current
  investigation focus changes. Do not append a chapter per working session.
- Replace outdated *current state* text in place. Move dated detail to the
  evidence note that owns it, and to the [research log](RESEARCH-LOG.md) only
  if the chronology matters.
- Keep it short enough to read in one pass. Details stay behind links.

## Canonical reference

Asphalt Duell only, hash-pinned:

- `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

eGames Mini Car Racing is out of scope ([ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md)).

## Current state

- Native SDL3/OpenGL vehicle viewer for all 104 known vehicle resources
  (8 model rows × 13 variants), with indexed textures, supported wheel
  assembly and an optional integer scanline preview.
- Native SDL3/OpenGL course viewer for DAT resources 0, 1, and 2. It opens on
  the partial course tile raster; `V` switches to the retained free-camera
  view of decoded 64×64 elevation grids and source triangle records in
  diagnostic colors.
- The original course background path is traced through `FUN_0044bd80` and
  its tile helpers. One isolated run captured the complete 640×460 RGB565
  background and a tile's decoder/color/lookup buffers. Portable code now
  builds the default palette swizzle from the owner constructor and resolves
  RGB565 masks to the channel shifts and widths. It uses those results with
  the captured course parameter to generate both lookup tables and matches
  all table bytes, the first 256 decoded words, working colors, and the tile's
  256 RGB565 pixels. One top-left clipped tile also matches all 99 visible
  pixels. The portable 512-row map compositor reproduces 293,081 of 294,400
  pixels for one captured course-0 camera state. It has 1,319 mismatches over
  67 tile cells; the concentration in nonzero-prefix patterns is observed but
  its cause is unknown. The compositor is displayed in the native viewer.
- Portable C++ libraries for the DAT index, record chain, resource 139,
  vehicle and course payloads, plus graphics-free render data.
- Isolated headless Wine/Xvfb runner for original-game observation.
- Not a playable game. Vehicle physics, collision response, race logic, audio,
  and the complete race-scene object/material pipeline remain unimplemented.

## Verified capabilities

Fidelity levels and wording follow [COMPARISON.md](COMPARISON.md); per-function
status is in [FUNCTION_MAP.md](FUNCTION_MAP.md); intentional differences are in
[DEVIATIONS.md](DEVIATIONS.md).

- 104/104 resources pass the native pipeline stages in the schema-9 report.
- Sampled live original vehicle geometry and mode-1 pixels match within the
  stated tolerances; see the MCR-06 baseline in [COMPARISON.md](COMPARISON.md#current-baseline-mcr-06-fidelity-boundary).
- The pinned executable loads resources 0, 1, and 2 in three isolated race
  samples. Its visible background is a camera-dependent tile raster drawn
  before the generic scene pass. The 28-byte course face table now has a static
  spatial path through `FUN_0044c640`, `FUN_00421d70`, and per-frame candidate
  collection in `FUN_0044c4c0`. The generic scene pass uses the course
  visibility map with separate object queues; no draw path from the course
  face table has been established. A later no-debug run reached an active-race
  frame near the start area; one active-race queue capture found a type-0 mesh
  with 198 vertices and 318 faces, distinct from the course object's
  268-vertex and 270-face tables. Its source resource and relationship to the
  course geometry remain unresolved.
- Static selector tables contain 50 candidate IDs (0–39 and 41–50), and all
  50 pass the portable map, height/triangle parser and geometry-preparation audit.
  This does not prove 50 UI-selectable tracks: row labels, exact UI traversal,
  remaining resource correlations, original captures, and native visual
  support are incomplete. See the
  [MCR-07 candidate matrix](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).

## Open questions

Remaining MCR-06 items are listed in [MCR-06-HANDOFF.md](MCR-06-HANDOFF.md).
MCR-07 follow-up questions:

1. Isolate the remaining 1,319 course-0 raster differences and verify more
   clipped-edge and camera states. The parsed course parameter now feeds the
   pattern lookup; the viewer currently uses the captured RGB565 masks rather
   than acquiring a host format.
2. Traverse the original course selector, correlate every displayed choice
   with its row/slot and resource ID, and collect race captures for each.
3. Trace generic scene objects to their source resources, compare native renders
   with original course frames, and document missing scenery/materials. The
   course face table's spatial consumers are now known statically, but no
   runtime face selection or course-face draw link has been captured. One
   active-race queue entry is now recorded, but its source resource is unknown.
4. Resolve MCR-06 row-mask semantics, live wheel-angle sampling, picker
   vertex-buffer lifecycle, and other original display formats as separately
   scoped work.

## Next technical milestone

MCR-07 has identified the visible course background renderer and connected
the portable map traversal to the native viewer. One course-0 state matches
293,081/294,400 RGB565 pixels; the remaining tile differences are unresolved.
Static analysis now traces course faces through spatial lookup and point-to-face
selection, but does not connect them to raster output. One isolated pre-race
entry for course resource 0 had zero point samples, so it yielded no selected
face. A separate no-debug run captured an active-race frame near the start
area. One active-race trace recorded `FUN_0044c0c0` and a single type-0 queued
mesh whose renderer tables differ from the loaded course object's tables; its
source resource is unknown. The debugger-assisted trace later showed a Wine
program-error dialog after the call and queue data had been captured.
Track-selector coverage, generic scene-object resource provenance,
original/native pairs for every identified track, and additional camera/clipping
comparisons remain open. Continue to defer gameplay and
physics until their own evidence and scope are ready.

## Reproduce

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py        # documentation validation
```

Viewer build and controls: [MCR-07 track viewer guide](MCR-07-TRACK-WORLD-VIEWER.md).

Test categories and per-category commands: [CONTRIBUTING.md](../CONTRIBUTING.md#test-categories).
Asset-dependent tests skip with code 77 when the canonical files are absent.

## Environment limitations

- Original-runtime experiments use the isolated headless runner only; see
  [AGENTS.md](../AGENTS.md) and the [workflow](WORKFLOW.md).
- Remote CI skips Draft PRs; local runs are the verification.
- The protected canonical-asset workflow (`.github/workflows/mcr06-protected-assets.yml`)
  is on `main` since PR #8, but no remote protected run exists. Checked with
  read-only `gh` on 2026-11-03: no repository environments (so
  `original-asset-validation` is not configured), zero repository self-hosted
  runners (none with `mcr-private-assets`), and no branch protection or rulesets
  on `main`. These checks cover repository-level settings only.
- Canonical assets and captures are local and ignored by Git.

## Where history lives

[MCR-06 handoff](MCR-06-HANDOFF.md) (milestone record), [research log](RESEARCH-LOG.md)
(chronology), [evidence](../analysis/evidence/README.md) (provenance).
