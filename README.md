# Mini Car Racing — decompilation & native Linux port

> **Research reconstruction — not a complete playable game.** This is an independent,
> evidence-driven reconstruction of **Asphalt Duell**, the project's canonical
> reference game. Compatibility with the eGames **Mini Car Racing** edition is
> outside the initial scope; equivalence between editions is unverified.

> **Documentation:** start at the [documentation index](docs/INDEX.md). To
> resume work, read the [project handoff](docs/HANDOFF.md); agents also read
> [AGENTS.md](AGENTS.md).

## Goal

Recover and verify Asphalt Duell's behavior, reimplement it in maintainable
**C++20**, and run natively on **Linux**, with future support for user-authored
tracks, vehicles, and mods. The project does **not** include the commercial game,
its executable, textures, sounds, or other proprietary assets.

## Status

| Milestone | Status |
| --- | --- |
| Research scaffold, CMake and tests | Ready |
| Asphalt Duell artifact identity | Verified locally; canonical reference build |
| REA/Ghidra investigation | Hash-bound startup, archive, vehicle-material, projected-face, scanline, and DirectDraw evidence; final presentation and visibility semantics remain open |
| `datfile.dat` content | 425-entry reader; bounded decoders include all 104 known vehicle resources |
| MCR-05 native vehicle viewer | Complete; SDL3/OpenGL viewer renders the 104-resource catalog |
| MCR-06 vehicle appearance reconstruction | Complete; indexed body textures, supported wheel assembly, and reproducible 104-resource pipeline; full original-image comparison remains open |
| MCR-07 course environment reconstruction | In progress; partial course-0 tile background is connected to the native viewer; full race scene, selectable-track inventory, and per-track comparisons remain open |
| Frontend route model | English native frontend, intro, mapped menus and same-process Time Trial entry/cancel/re-entry are implemented; profile persistence and Championship race execution remain open |
| Native game window/input/audio | SDL3 frontend plays the English intro and menu SFX; a native Time Trial race window is integrated in the same process |
| Gameplay-compatible vertical slice | Not started |
| Full campaign and mod tooling | Not started |

## Quick start (Linux)

Prerequisites: CMake >= 3.21, Ninja, a C++20 compiler, SDL3 >= 3.2.0, and an
OpenGL 3.3-capable driver for the viewer. Python 3 is optional for the
inventory tool and Python tests. The [core preset](CMakePresets.json) builds
non-graphical tools and tests without SDL3 or OpenGL.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
./build/dev/mini-car-racing --version
./build/dev/mcr_vehicle_viewer --dat extracted/asphalt-duell/datfile.dat
```

`mini-car-racing` starts the English intro and native frontend, then supports
the mapped menus and an in-process Time Trial route using the ignored local
DAT and system font. It is not a complete recreation of Asphalt Duell; the
Championship race backend and original/native pixel and audio parity remain
open. The vehicle catalog viewer is a separate diagnostic application. See
the [project handoff](docs/HANDOFF.md), [frontend route map](docs/FRONTEND-STATE-GRAPH.md),
and [MCR-05 viewer guide](docs/MCR-05-NATIVE-VEHICLE-VIEWER.md).

To test the graphics-free build independently:

```sh
cmake --preset core
cmake --build --preset core
ctest --preset core
```

See the [project handoff](docs/HANDOFF.md) for the current state and the
[MCR-06 handoff](docs/MCR-06-HANDOFF.md) for the evidence boundary,
104-resource status, validation results, and deferred fidelity work.

To regenerate the metadata-only catalog from your local extracted archive:

```sh
./build/dev/mcr_datfile_catalog extracted/asphalt-duell/datfile.dat --sample-bytes 256 > analysis/evidence/datfile-catalog.json
```

The catalog reports resource IDs, extents, recognized signatures, bounded
sample entropy and repeated-prefix ID groups. It does not include payload
bytes. Resource 139 is structurally decoded in C++ but is not yet identified
as an image, track or vehicle format.

## Begin the reverse engineering research

1. Obtain your **own authorized copy** of Asphalt Duell. Do not commit it,
   upload it to issues, or share extracted assets.
2. Place the game files under `original/asphalt-duell/` (gitignored). Avoid
   executing unknown installers on your main OS.
3. Inventory the reference copy without running its executable:

   ```sh
   python3 tools/inventory.py original/asphalt-duell --out analysis/asphalt-inventory.json
   ```

4. Read the [canonical-edition decision](docs/decisions/0001-ASPHALT-DUELL-REFERENCE.md),
   [historical MCR-00 goal](docs/GOAL-00.md), and
   [evidence workflow](docs/WORKFLOW.md).

The isolated picker workflow and process-memory probes cover all eight
displayed vehicle rows and match each sampled row's indexed material buffers
to variant 8. Started-race samples also bind all eight rows to their DAT
geometry and compare covered mode-1 pixels with near-time original captures.
These results do not establish full viewer-to-original image parity or a
playable port. Start with
the [artifact inventory](analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md),
[reader evidence](analysis/evidence/DATFILE-READER.md),
[format specification](formats/DATFILE.md), and
[platform map](analysis/evidence/STARTUP-AND-PLATFORM.md). The original
executable has only been run through the isolated Wine workflow; the native
frontend and Time Trial slice are not evidence of full original gameplay
compatibility.

Analysis JSON reports contain derived metadata such as filenames, hashes,
resource extents, and bounded sample statistics; they do not contain the
original payload bytes. Review report contents before publication.

## Rendering technology

- C++20, CMake, CTest (already active).
- REA + Ghidra for Windows PE investigation (external tools, not vendored).
- SDL3 for viewer window/input/events and OpenGL 3.3 Core for the native 3D
  vehicle viewer; see [ADR-0002](docs/decisions/0002-NATIVE-VEHICLE-RENDERER.md).
- Keep portable parsing and mesh preparation independent from SDL3/OpenGL.
- Data-driven content and versioned mod manifests **after** we understand the
  game's resource formats and loading behavior.
- Linux-first builds; an isolated Windows or Wine runtime may later serve as a
  behavioral reference, with separate authorization.

## Project layout

| Directory | Purpose |
| --- | --- |
| `analysis/` | Evidence templates, baselines, reproducible experiments |
| `assets/` | Notes about asset conversion, future redistributable assets |
| `docs/` | Research plan, architecture, decisions, reproducibility |
| `formats/` | Reverse-engineered format specifications and future parsers |
| `include/mcr/`, `src/` | Platform-independent C++ and eventual adapters |
| `mods/` | Proposed mod schema, examples and documentation |
| `tests/` | Unit, format, regression and future golden-data tests |
| `tools/` | Static inventory and research helper scripts |
| `original/`, `extracted/` | Local game bytes, **ignored by Git** |

See the [documentation index](docs/INDEX.md), [roadmap](docs/ROADMAP.md), [architecture](docs/ARCHITECTURE.md),
[legal/release boundary](docs/LEGAL.md), [contribution policy](CONTRIBUTING.md),
and [REA workflow](docs/WORKFLOW.md).

## Upstream information and credits

Research pointers, not copied code: [REA](https://github.com/morluto/rea),
[REA installation](https://github.com/morluto/rea/blob/main/docs/installation.md),
[Ghidra](https://github.com/NationalSecurityAgency/ghidra),
[SDL3](https://wiki.libsdl.org/SDL3/README-cmake),
[game background](https://www.pcgamingwiki.com/wiki/Mini_Car_Racing).
Mini Car Racing and Asphalt Duell are trademarks/names of their respective
owners; this project is not affiliated with them. No open-source license is
selected for reconstructed code yet; see `docs/LEGAL.md` before distribution.

