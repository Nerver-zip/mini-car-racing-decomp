# Mini Car Racing — decompilation & native Linux port

> **Research scaffold — not a playable game yet.** This is an independent,
> evidence-driven reconstruction of **Asphalt Duell**, the project's canonical
> reference game. Compatibility with the eGames **Mini Car Racing** edition is
> outside the initial scope; equivalence between editions is unverified.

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
| REA/Ghidra investigation | Static startup/archive/DirectDraw/DirectSound paths plus MCR-04 vehicle loading and MCR-05 palette, face-channel, and normal helpers; final draw path remains open |
| `datfile.dat` content | 425-entry reader; bounded decoders include all 104 known vehicle resources |
| MCR-05 native vehicle viewer | Active; SDL3/OpenGL viewer renders and validates all 104 resources; material fidelity is diagnostic |
| Native game window/input/audio | Vehicle-viewer window and controls exist; game timing/audio/gameplay are not implemented |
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

The CLI still only identifies the reconstruction project. The viewer is a
separate native Linux application; it does not run the original executable.
See the [MCR-05 viewer guide](docs/mcr-05-native-vehicle-viewer.md) for
controls, material caveats, and the complete catalog-validation command.

To test the graphics-free build independently:

```sh
cmake --preset core
cmake --build --preset core
ctest --preset core
```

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

4. Read the [canonical-edition decision](docs/decisions/0001-asphalt-duell-reference.md),
   [historical MCR-00 goal](docs/goal-00.md), and
   [evidence workflow](docs/workflow.md).

The static startup baseline and isolated Wine workflow have captured the
driver and vehicle picker, including `Micro` and `Kleinwagen`; later picker
choices are recorded as step-based inferences. No full gameplay or renderer
compatibility is claimed. Start with
the [artifact inventory](analysis/evidence/asphalt-duell-artifacts.md),
[reader evidence](analysis/evidence/datfile-reader.md),
[format specification](formats/datfile.md), and
[platform map](analysis/evidence/startup-and-platform.md). The original
executable has only been run through the isolated Wine workflow; this
repository does not claim a playable port.

Analysis JSON reports contain derived metadata such as filenames, hashes,
resource extents, and bounded sample statistics; they do not contain the
original payload bytes. Review report contents before publication.

## Rendering technology

- C++20, CMake, CTest (already active).
- REA + Ghidra for Windows PE investigation (external tools, not vendored).
- SDL3 for viewer window/input/events and OpenGL 3.3 Core for the native 3D
  vehicle viewer; see [ADR-0002](docs/decisions/0002-native-vehicle-renderer.md).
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

See [roadmap](docs/roadmap.md), [architecture](docs/architecture.md),
[legal/release boundary](docs/legal.md), [contribution policy](CONTRIBUTING.md),
and [REA workflow](docs/workflow.md).

## Upstream information and credits

Research pointers, not copied code: [REA](https://github.com/morluto/rea),
[REA installation](https://github.com/morluto/rea/blob/main/docs/installation.md),
[Ghidra](https://github.com/NationalSecurityAgency/ghidra),
[SDL3](https://wiki.libsdl.org/SDL3/README-cmake),
[game background](https://www.pcgamingwiki.com/wiki/Mini_Car_Racing).
Mini Car Racing and Asphalt Duell are trademarks/names of their respective
owners; this project is not affiliated with them. No open-source license is
selected for reconstructed code yet; see `docs/legal.md` before distribution.

