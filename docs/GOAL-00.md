---
title: "MCR-00 Historical Research Brief"
summary: "Original MCR-00 instructions written before the canonical edition was chosen. Historical; the current scope is Asphalt Duell only (ADR-0001)."
category: guide
status: historical
tags:
  - history
  - mcr-00
---

# /goal — MCR-00: Establish a reproducible reverse-engineering baseline

> **Historical research brief.** This document records the original MCR-00
> instructions, written before selecting a canonical edition. The current
> project scope is **Asphalt Duell only** per
> [ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md). Cross-edition
> comparison is not required, and runtime observation is deferred until
> separately authorized. Follow `docs/ROADMAP.md` for active milestone gates.

## Objective

Identify the exact Mini Car Racing / Asphalt Duell binary builds, understand
their startup and asset-loading surfaces, establish an original-game reference
run, and deliver a prioritized implementation plan **without inventing code**.

## Inputs and constraints

- Inspect only legally obtained files already placed under `original/`.
- Work on a private research branch from `main`, with one cohesive PR.
- Do not add the original EXE, archives, textures, ripped audio, or raw
  decompiler output to version control.
- Do not install system-wide tools or execute the Windows game without the
  owner's approval and a suitable isolated environment.
- REA and Ghidra should be preferred for native PE analysis when available;
  do not pretend a missing provider succeeded.

## Work packages

1. **Inventory:** use `tools/inventory.py` for each edition, identify PE
   architecture, launcher vs game binary, dependencies, version/hash, data
   files and suspiciously packed resources. Publish an anonymized summary.
2. **Static map:** imports, sections, entry point and main loop, window/input,
   graphics API, file/archive loading, car/track/menu entry points. For every
   claim include disassembly or RVA references tied to a binary hash.
3. **Reference behavior:** record install/run pathway, resolution, controls,
   settings, and at least one reproducible driving sequence if execution is
   possible. Keep captured video and proprietary data local.
4. **Formats:** rank candidate map/vehicle/audio archives, report known and
   unknown signatures, propose a minimal reader for the next PR.
5. **Design gate:** decide actual rendering/API approach from observations,
   and choose one testable vertical-slice target for MCR-01.

## Deliverables

- `docs/RESEARCH-LOG.md` updated with findings and explicit uncertainty.
- Evidence notes in `analysis/evidence/`, with checksums and source RVAs.
- An inventory summary (filenames/hashes only after review).
- A small subsystem map and one proposed executable regression test.
- A PR body with limitations, reproduction commands and next milestones.

## Definition of done

- Every binary-specific finding references the correct SHA-256.
- DirectDraw vs Direct3D ambiguity is resolved or explicitly marked blocked.
- No copyrighted bytes or user-owned executables entered Git history.
- `cmake --preset dev`, `cmake --build --preset dev`, `ctest --preset dev`
  still pass, independently of game files.
- No untested claim of a complete game decompilation or Linux port.

