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

Last updated after: **MCR-06** (PR #8, squash commit
`a9e11c525bfd331157e83cf1b081a2d03940f5d2`) and the documentation refactor.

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
- Portable, graphics-free C++ libraries for the DAT index, record chain,
  resource 139, mesh payload, vehicle resource map and render data.
- Isolated headless Wine/Xvfb runner for original-game observation.
- Not a playable game. No gameplay, physics, audio, tracks or save files.

## Verified capabilities

Fidelity levels and wording follow [COMPARISON.md](COMPARISON.md); per-function
status is in [FUNCTION_MAP.md](FUNCTION_MAP.md); intentional differences are in
[DEVIATIONS.md](DEVIATIONS.md).

- 104/104 resources pass the native pipeline stages in the schema-9 report.
- Sampled live original vehicle geometry and mode-1 pixels match within the
  stated tolerances; see the MCR-06 baseline in [COMPARISON.md](COMPARISON.md#current-baseline-mcr-06-fidelity-boundary).

## Open questions

Deferred from MCR-06 (full list in [MCR-06-HANDOFF.md](MCR-06-HANDOFF.md)):

1. Frame-matched original-versus-viewer image comparison (all rows
   `NOT_COMPARED`).
2. Course row-mask application (`NOT_APPLIED`) and native flag semantics.
3. Picker vertex-buffer lifecycle; exact submitted DAT-to-pixel pointer.
4. Live wheel-angle sampling and nonzero-angle projection.
5. Other original display formats beyond the observed RGB565 run.

## Next technical milestone

Not yet chosen: **MCR-07 has not started.** The [roadmap](ROADMAP.md) M2
(native vertical slice) is the next gate: car controls, collision and track
boundaries need new evidence. Choose the scope with the maintainer before
investigating, and record it here.

## Reproduce

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py        # documentation validation
```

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
