---
title: "ADR-0001: Asphalt Duell as Canonical Reference"
summary: "Accepted decision making the hash-pinned Asphalt Duell build the sole reference; eGames Mini Car Racing is out of scope."
category: decision
status: current
tags:
  - adr
  - scope
---

# ADR-0001 — Asphalt Duell as the canonical reference

- **Status:** Accepted
- **Date:** 2026-10-31
- **Decision owner:** Project maintainer

## Context

The project began as a reconstruction of Mini Car Racing as distributed by
eGames. Its initial static investigation used an Asphalt Duell disc image.
The reference binary, launcher, and archive are available locally and
have already produced reproducible Ghidra/REA evidence and a bounded C++
archive-index reader. A separate eGames executable is not available, and
equivalence between the editions has not been established.

Anecdotal reports describe Asphalt Duell as more stable; this has not been
verified by a reference runtime test and is not the technical basis for
the choice. Maintaining a multi-edition compatibility gate would add work
without advancing the immediate Linux-port and modding goals.

## Decision

1. **Asphalt Duell is the sole canonical reference** for the initial
   reverse engineering, C++20 reconstruction, native Linux port, and future
   track/vehicle/mod tooling.
2. The current pinned game executable is `AsphaltDuell.exe`, SHA-256
   `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
   The associated `datfile.dat` SHA-256 is
   `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
3. **Compatibility with the eGames Mini Car Racing edition is not required**
   for M0 or subsequent milestones. No comparison with `minicar.exe` is a
   merge or release gate.
4. A different binary hash or edition must not silently inherit resource
   layouts, RVAs, behavior, or compatibility claims from this reference.
   Supporting another edition would require a separate scoped decision.
5. Runtime reference testing remains useful for fidelity but still needs
   separate authorization and an isolated execution environment.

## Consequences

- The project retains its existing repository name while clearly identifying
  Asphalt Duell as its reference game.
- M0 is judged by its static evidence and archive-index parser; no eGames
  comparison or original-game execution is required for this milestone.
- The next investigation prioritizes `datfile.dat` payloads, including
  entry 139, and eventual car/track decoding.
- The documented similarities, differences, and relative stability of other
  editions remain **unverified**, not assumed.
- Original game bytes remain in gitignored local directories; no proprietary
  payloads are committed.
