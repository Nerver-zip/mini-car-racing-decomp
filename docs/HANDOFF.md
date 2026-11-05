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
- The original course background path is traced through `FUN_0044bd80` and
  its tile helpers. One isolated run captured the complete 640×460 RGB565
  background and a tile's decoder/color/lookup buffers. Portable code now
  builds the default palette swizzle from the owner constructor and resolves
  RGB565 masks to the channel shifts and widths. It uses those results with
  the captured course parameter to generate both lookup tables and matches
  all table bytes, the first 256 decoded words, working colors, and the tile's
  256 RGB565 pixels. One top-left clipped tile also matches all 99
  visible pixels. The 512-row course map is decoded for all 50 static
  candidates; two course-0 map cells match captured tile patterns exactly.
  No course raster is rendered by the native viewer yet.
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
- The pinned executable loads resources 0, 1, and 2 in three isolated race
  samples. Its visible background is a camera-dependent tile raster drawn
  before the generic scene pass. The height/triangle data is consumed by
  spatial routines; its complete role in visible drawing is unresolved.
- Static selector tables contain 50 candidate IDs (0–39 and 41–50), and all
  50 pass the portable map, height/triangle parser and geometry-preparation audit.
  This does not prove 50 UI-selectable tracks: row labels, exact UI traversal,
  remaining resource correlations, original captures, and native visual
  support are incomplete. See the
  [MCR-07 candidate matrix](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).

## Open questions

Remaining MCR-06 items are listed in [MCR-06-HANDOFF.md](MCR-06-HANDOFF.md).
MCR-07 follow-up questions:

1. Connect resource header word 2 to the pattern lookup, provide the selected
   pixel-format masks to the field resolver, implement the `FUN_0044bd80` tile
   loop, and verify further clipped-draw and camera cases so the native viewer
   can compose the environment. The default 4×4 palette swizzle and the
   captured RGB565 field derivation are already implemented and compared.
2. Traverse the original course selector, correlate every displayed choice
   with its row/slot and resource ID, and collect race captures for each.
3. Compare native renders with original course frames and document missing
   scenery, materials, and environment objects.
4. Resolve MCR-06 row-mask semantics, live wheel-angle sampling, picker
   vertex-buffer lifecycle, and other original display formats as separately
   scoped work.

## Next technical milestone

MCR-07 has identified the visible course background renderer and matched one
captured state: the portable code constructs the default palette swizzle from
the owner constructor, resolves the RGB565 channel masks, and uses the
captured course parameter to generate both full lookup tables. It matches
those outputs plus one tile's decoded prefix, working colors, and full RGB565
output. It also matches 99 pixels from one clipped edge tile.
The course map tables are decoded for all 50 static candidates, and two map
cell patterns match the capture exactly. Connecting the course parameter and
selected format masks to lookup generation, the portable tile loop, other
clip bounds and camera cases, and viewer integration remain open. Track
inventory and original/native comparisons remain acceptance blockers.
Continue to defer gameplay and physics until their own evidence and scope are
ready.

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
