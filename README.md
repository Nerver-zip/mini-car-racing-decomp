# Mini Car Racing — decompilation & native Windows and Linux port

This independent C++20 project reconstructs **Asphalt Duell** for Windows and Linux.
The native game runs Time Trial, Versus, Fun modes and Championship
using local game data. [Linux LAN play](docs/MCR-16-LAN-REPORT.md)
supports local and remote drivers in Versus, all three Fun modes and Championship. Compatibility with the
eGames Mini Car Racing edition is unverified and outside the project scope.

[Play](docs/LAUNCHER.md#for-players) · [Build and test](#quick-start-linux) · [Find code and tests](docs/ARCHITECTURE.md#where-to-change-something) · [Current handoff](docs/HANDOFF.md) · [Documentation index](docs/INDEX.md)

Agents should read [AGENTS.md](AGENTS.md) first.

## Goal

Recover the behavior of the [canonical build](docs/decisions/0001-ASPHALT-DUELL-REFERENCE.md)
and verify each implemented part against the available evidence. Long-term
plans include user-authored tracks, vehicles and mods. The repository excludes
the commercial executable, textures, sounds and other proprietary assets.

## Status

| Milestone | Status |
| --- | --- |
| Research scaffold, CMake and tests | Ready |
| Asphalt Duell artifact identity | Verified locally; canonical reference build |
| REA/Ghidra investigation | Hash-bound startup, archive, vehicle-material, projected-face, scanline, and DirectDraw evidence; final presentation and visibility semantics remain open |
| `datfile.dat` content | 425-entry reader; bounded decoders include all 104 known vehicle resources |
| MCR-05 native vehicle viewer | Complete; SDL3/OpenGL viewer renders the 104-resource catalog |
| MCR-06 vehicle appearance reconstruction | Complete; indexed body textures, supported wheel assembly, and reproducible 104-resource pipeline; full original-image comparison remains open |
| MCR-07 course environment reconstruction | Native runtime loads all 11 Fun worlds (DAT 41–51); broad original/native scene parity remains open |
| Frontend route model | The English frontend launches Time Trial, single-human Versus, three offline Fun modes and Championship. Drivers, settings, records and Single Player promotions persist locally. |
| Native game window/input/audio | SDL3 frontend and race window stay in one process; race and menu audio are integrated, with output parity still open |
| Offline Fun | All 33 mode and world combinations launch natively. [Rule comparisons](analysis/evidence/FUN-MODE-RULE-STATIC.md) describe the limits of solo play. |
| MCR-12 and MCR-13 | Merged solo Fun and combat work. [Equipment comparison limits](analysis/evidence/MCR-13-PARITY-MATRIX.md) remain open. |
| [MCR-14 opponents](analysis/evidence/MCR-14-CPU.md) | One local driver can race up to seven live CPUs. Course 0 has two-car differential checks at all three difficulties. All 35 tracks finish in native full-grid testing at each level. Original comparisons also cover a course 4 holdout, seven opponents at launch and high-budget equipment. |
| [MCR-15 Championship](docs/MCR-15-CHAMPIONSHIP-REPORT.md) | Solo and local campaigns run through the final league. Release validation and physical monitor checks remain open. |
| [MCR-16 LAN](docs/MCR-16-LAN-REPORT.md) | Native Linux peers discover games, shop, chat, play Versus, Fun matches and Championship leagues, and rematch. |
| [MCR-18 desktop packages](docs/MCR-18-DESKTOP-REPORT.md) | Windows and Linux builds play together on a LAN. |
| [MCR-19 launcher](docs/LAUNCHER.md) | A setup program copies the player's own files, then installs, updates, repairs and rolls back the game. No public release exists yet. |
| Mod tooling | Not started |

## Quick start (Linux)

### Build and test without game files

Both presets use CMake 3.21 or newer, Ninja and a C++20 compiler. The
full test suite uses Python 3 and NumPy for the asset-free image comparison
checks. Start with `core` for the portable libraries, CLI tools and tests.
This preset needs no SDL or OpenGL.

```sh
cmake --preset core
cmake --build --preset core
ctest --preset core --output-on-failure
```

The `dev` preset adds the native frontend, viewers and renderer tests.
Install SDL3 3.2 or newer and OpenGL 3.3 support. The headless renderer
checks use `xvfb-run` on Linux.

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
./build/dev/mini-car-racing --version
```

A checkout without local media or private captures will report skips.
See the [test categories](CONTRIBUTING.md#test-categories) for prerequisites
and the [focused commands](docs/ARCHITECTURE.md#focused-tests) for quick checks.

### Build the player downloads

```sh
packaging/package.sh linux
packaging/package.sh windows
```

This needs Docker and the two images in `packaging/docker/`. `dist/` then
holds a setup program for each system. Players do not need the rest of this
page: see the [launcher guide](docs/LAUNCHER.md) and, for publishing, the
[release guide](docs/RELEASING.md).

### Run with local game data

The frontend looks for `extracted/asphalt-duell/datfile.dat` and
`extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin`. Use your own
authorized copy. To select other paths, pass `--dat` and `--font8`.

```sh
./build/dev/mini-car-racing
```

Time Trial stores course records and driver names in the local profile.
The three [Fun modes](analysis/evidence/FUN-MODE-RULE-STATIC.md) run on
[11 worlds](analysis/evidence/FUN-TRACK-WORLD-MAPPING.md) in solo
practice and on a LAN. Versus and Championship initialize CPU competitors. Local
split-screen racing is available in Championship. For Linux TCP/IP play,
see the [LAN walkthrough and validation status](docs/MCR-16-LAN-REPORT.md). See the [frontend route map](docs/FRONTEND-STATE-GRAPH.md)
for menu coverage.

To race the computer, open Multiplayer and choose one driver, no network
and Versus-Mode. Select the difficulty, laps, computer count and budget.
Buy a car and use Start to choose a track. The defaults are Medium, four
laps, seven computers and 10,000 credits. Escape opens the race menu. After finishing, acknowledge
Race results and Overall Rating, then use Start again for another race.
The game reads CPU names from a matching local executable when available.

For **Championship**, choose Single Player, a driver and New Championship.
Choose a difficulty, buy a car and spend any remaining credits in the garage.
Start launches the scheduled four-lap race. Cash pickups contribute to Extras
at settlement. Both finishing and cancelling lead to results, then ratings.
After ten races the qualifiers advance. Seven promotions lead to the Moon.
Load Championship resumes at the last saved league entry for that driver.
Quitting mid-league loses progress since that promotion. Starting over asks
before clearing a save. Use a separate profile for testing.

For **local Championship**, choose Multiplayer without networking, select
the drivers and Championship. Check each driver's controls for overlapping
keys. Each player buys a car and presses Start in turn. The last Start launches
one shared race with a view per remaining player. Local promotions stay in
memory. On the Moon, the final rating determines the champions. Each eliminated
driver gets a notice. If a human wins, the ending film plays before the main
menu returns. See [the current limits](docs/HANDOFF.md#where-to-start-championship)
for the evidence behind these routes.

### Inspect local data

The [vehicle viewer](docs/MCR-05-NATIVE-VEHICLE-VIEWER.md) is a separate
diagnostic tool. The [MCR-06 report](docs/MCR-06-HANDOFF.md) documents
validation across 104 resources and the remaining visual differences.

```sh
./build/dev/mcr_vehicle_viewer --dat extracted/asphalt-duell/datfile.dat
```

Use the catalog tool to regenerate the metadata report from your extracted archive.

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
complete playable port. The offline Fun sessions are a scoped single-player
milestone, not full original gameplay parity. Start with
the [artifact inventory](analysis/evidence/ASPHALT-DUELL-ARTIFACTS.md),
[reader evidence](analysis/evidence/DATFILE-READER.md),
[format specification](formats/DATFILE.md), and
[platform map](analysis/evidence/STARTUP-AND-PLATFORM.md). The original
executable has only been run through the isolated Wine workflow; the native
frontend, Time Trial route, and offline Fun sessions do not establish full
original gameplay compatibility.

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
- Authorized reference runs use [isolated Wine](docs/WORKFLOW.md). The
  [state oracle](docs/QA-HARNESS.md#differential-state-oracle) can reuse
  verified captures when only the C++ code changes.

## Project layout

The [code map](docs/ARCHITECTURE.md#where-to-change-something) pairs each
common task with its source files and tests. See the
[handoff](docs/HANDOFF.md#where-to-start-championship) for Championship
entry points and the current limits.

| Directory | Purpose |
| --- | --- |
| `analysis/` | Evidence, executable inventory, state oracle and reproducible experiments |
| `cmake/` | Portable and native targets, tools, CTest registrations and optional asset checks |
| `assets/` | Notes about asset conversion, future redistributable assets |
| `docs/` | Research plan, architecture, decisions, reproducibility |
| `formats/` | Reverse-engineered format specifications. The C++ readers live under `src/formats/`. |
| `include/mcr/` | Shared interfaces and portable types |
| `src/app/` | Frontend, session handoff, race views and fixed-step loop |
| `src/simulation/` | Vehicle physics, race modes, opponents, results and replays |
| `src/render/`, `src/audio/`, `src/platform/` | Scene data, drawing, mixing and device adapters |
| `mods/` | Proposed mod schema, examples and documentation |
| `tests/` | C++ tests grouped by subsystem, Python checks and asset-free fixtures |
| `tools/` | Inspection, replay and comparison executables |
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

