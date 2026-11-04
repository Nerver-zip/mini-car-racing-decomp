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
- Native SDL3/OpenGL free-camera course viewer for DAT resources 0, 1, and 2.
  It draws decoded 64×64 elevation grids and source triangle records in
  diagnostic colors.
- Portable C++ libraries for the DAT index, record chain, resource 139,
  vehicle and course payloads, plus graphics-free render data.
- Isolated headless Wine/Xvfb runner for original-game observation.
- Not a playable game. Vehicle physics, collision response, race logic, audio,
  scenery, and original course materials remain unimplemented.

## Verified capabilities

Fidelity levels and wording follow [COMPARISON.md](COMPARISON.md); per-function
status is in [FUNCTION_MAP.md](FUNCTION_MAP.md); intentional differences are in
[DEVIATIONS.md](DEVIATIONS.md).

- 104/104 resources pass the native pipeline stages in the schema-9 report.
- Sampled live original vehicle geometry and mode-1 pixels match within the
  stated tolerances; see the MCR-06 baseline in [COMPARISON.md](COMPARISON.md#current-baseline-mcr-06-fidelity-boundary).
- The pinned executable loads a course object from DAT resources selected as
  IDs 0, 1, and 2 in three isolated race samples. Each resource includes a
  64×64 height grid and indexed triangle records; the viewer decodes and
  displays both. See the [MCR-07 evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
- The triangles are proven course spatial data, but their original visible
  draw role is not established. Diagnostic colors and camera projection do
  not claim renderer parity.

## Open questions

Remaining MCR-06 items are listed in [MCR-06-HANDOFF.md](MCR-06-HANDOFF.md).
MCR-07 follow-up questions:

1. Trace decoded course triangles and height samples to original scene drawing
   submissions; identify whether additional DAT resources supply visible road,
   markings, scenery, or objects.
2. Determine the precise world axis convention and compare identifiable
   original landmarks and geometry with the diagnostic scene.
3. Resolve MCR-06 row-mask semantics, live wheel-angle sampling, picker
   vertex-buffer lifecycle, and other original display formats as separately
   scoped work.

## Next technical milestone

MCR-07 establishes a bounded course-world decoder and a native inspection
viewer. The next technical step is to follow one decoded triangle or a sampled
ground point through the original drawing path, then identify any additional
environment resources required to render visible road and scenery. Continue
to defer gameplay and physics until their own evidence and scope are ready.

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
