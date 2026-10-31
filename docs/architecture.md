# Architecture proposal (subject to reverse-engineering evidence)

```text
Application / menus / config / saves
    |
    +-- Game rules: modes, races, AI, combat
    |      |
    |      +-- Simulation: deterministic time, cars, physics, collision
    |      +-- Content model: tracks, vehicles, items
    |
    +-- Content service: base assets -> validated mod overrides
    |      |
    |      +-- Legacy resource readers / local conversion
    |
    +-- Platform abstraction
           +-- SDL3 window / input / audio (proposed)
           +-- Rendering backend (TBD from PE/API evidence)
           +-- Native filesystem / timing
```

Only the foundational `mcr_core` version stub exists so far. Do **not** infer
that the folders imply finished implementations or discovered original systems.

## Implementation boundaries

1. `include/mcr/core/`, `src/core/`: portable game-logic primitives and
   deterministic state transitions, not coupled to platform calls.
2. `src/platform/` (future): window/input/audio/timer adapters; keep graphics
   backend replaceable.
3. `formats/` and future `src/formats/`: safe binary parsers; explicit field
   widths, endian conversions, bounds and version tests.
4. `src/content/` (future): normalized content model, legacy-resource loading
   and eventual mod resolution.
5. `tests/`: compare recovered functions against fixtures, golden traces or
   captured original behavior; distinguish unit from compatibility tests.

## Design decisions and questions

- **Chosen:** C++20 and CMake for a native, cross-platform codebase.
- **Tentative:** SDL3 for input/window/audio. It is not integrated yet.
- **Open:** 2D DirectDraw blits vs Direct3D rendering or a combination.
- **Open:** original physics precision and frame-rate dependence.
- **Open:** track geometry, archive formats, model/sprite representation.
- **Open:** source redistribution permissions and future license.

## Fidelity policy

Recovered logic and modern interfaces should be separated. Name functions and
fields conservatively; use `unknown_...` where identity is uncertain. For every
algorithm, state original source RVA, input/output observations, test vectors,
and any intended difference from the original. Do not silently "improve" game
rules during the parity stage.

