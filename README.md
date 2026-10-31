# Mini Car Racing — decompilation & native Linux port

> **Research scaffold — not a playable game yet.** This is an independent,
> evidence-driven reconstruction project for **Mini Car Racing / Asphalt
> Duell**. The release year and relationship between editions have not been
> independently verified from local artifacts.

## Goal

Recover and verify the original behavior, reimplement it in maintainable
**C++20**, and run natively on **Linux**, with future support for user-authored
tracks, vehicles, and mods. The project does **not** include the commercial game,
its executable, textures, sounds, or other proprietary assets.

## Status

| Milestone | Status |
| --- | --- |
| Research scaffold, CMake and tests | Ready |
| Asphalt Duell artifact identity | Verified locally; eGames edition unavailable |
| REA/Ghidra investigation | Static startup, archive, DirectDraw and DirectSound paths mapped |
| `datfile.dat` index | Initial 425-entry specification and bounded parser; payloads mostly unknown |
| Native window/renderer/input/audio | Not started |
| Gameplay-compatible vertical slice | Not started |
| Full campaign and mod tooling | Not started |

## Quick start (Linux)

Prerequisites: CMake >= 3.21, Ninja, C++20 compiler; Python 3 is optional for
the inventory tool and its tests.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
./build/dev/mini-car-racing --version
```

The CLI currently only identifies the reconstruction project; it deliberately
does not pretend to run the original game.

## Begin the reverse engineering research

1. Obtain your **own authorized copy** of Mini Car Racing or Asphalt Duell. Do
   not commit it, upload it to issues, or share extracted assets.
2. Place the installed game files in `original/` (gitignored). Keep each
   edition in its own subdirectory, e.g. `original/minicar-egames/` and
   `original/asphalt-duell/`. Avoid executing unknown installers on your main OS.
3. Inventory each edition without running its executable:

   ```sh
   python3 tools/inventory.py original/minicar-egames --out analysis/minicar-inventory.json
   python3 tools/inventory.py original/asphalt-duell --out analysis/asphalt-inventory.json
   ```

4. Follow [the first agent goal](docs/goal-00.md) and
   [the evidence workflow](docs/workflow.md).

The current static baseline covers one Asphalt Duell image only. Start with
the [artifact inventory](analysis/evidence/asphalt-duell-artifacts.md),
[reader evidence](analysis/evidence/datfile-reader.md),
[format specification](formats/datfile.md), and
[platform map](analysis/evidence/startup-and-platform.md). The original game
has not been executed, and this repository does not claim a playable port.

`analysis/*.json` inventories contain filenames and hashes, not original bytes.
Review their contents before deciding whether to publish them.

## Intended technology

- C++20, CMake, CTest (already active).
- REA + Ghidra for Windows PE investigation (external tools, not vendored).
- SDL3 for portable window/input/audio **provisionally**; choose the actual
  rendering backend only after inspecting DirectDraw/Direct3D calls and content.
- Data-driven content and versioned mod manifests **after** we understand the
  game's resource formats and loading behavior.
- Linux-first builds; Windows may remain a comparison target.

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

