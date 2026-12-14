# Contributing to the reconstruction

Before submitting changes, read `AGENTS.md`, `docs/HANDOFF.md`, `docs/WORKFLOW.md`
and `docs/LEGAL.md`; `docs/INDEX.md` maps all other documentation.

Each analysis or implementation PR should provide:

1. The goal, scope and version/binary hash being investigated.
2. An evidence note pointing to instruction RVAs, runtime observations or
   established format samples. Separate verified findings from guesses.
3. Reproduction commands and tests, including a headless path that does not
   depend on copyrighted data.
4. Compatibility results or honest documentation of missing reference inputs.
5. A copyright/provenance check of every new file.

Contribute original code and independently written tests only. Do not attach
game binaries, ripped resources or massive generated decompiler output.

The current milestone is recorded in [docs/HANDOFF.md](docs/HANDOFF.md).
[docs/GOAL-00.md](docs/GOAL-00.md) is the historical MCR-00 research brief, not
the active plan; follow `docs/HANDOFF.md` and `docs/ROADMAP.md` for current work.

## Finding code and tests

The [code map](docs/ARCHITECTURE.md#where-to-change-something) connects
features to owners and checks. Keep shared C++ interfaces in `include/mcr/`
and private headers with the sources that use them. Find the corresponding
target and test registrations in [cmake/](cmake/).

C++ tests are grouped under `tests/app/`, `tests/audio/`, `tests/formats/`,
`tests/fun/`, `tests/render/`, `tests/simulation/` and `tests/versus/`.
For a conventional unit test, `mcr_unit_test(app/race_session mcr_race_session)`
builds `tests/app/race_session_test.cpp` as `mcr_race_session_tests` and
registers `race-session`. Preserve existing test names and skip conditions
when moving files. The [focused commands](docs/ARCHITECTURE.md#focused-tests)
help during iteration.

## Test categories

Run every command from the repository root. Normal local verification needs no
proprietary assets. Asset-dependent tests look for the canonical files at their
ignored default paths; when those files are absent they exit with code 77,
which CTest reports as *Skipped*. A present file that fails its hash or size
check fails the test instead of skipping.

Run both presets and the documentation and inventory checks before committing.

```sh
cmake --preset dev  && cmake --build --preset dev  && ctest --preset dev  --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_preservation_audit.py --check
```

CTest's "100% tests passed" line also counts *Skipped* tests, so read the
skipped list printed after the summary.

| Category | Example CTest tests (`dev` preset) | Needs |
| --- | --- | --- |
| Pure unit: one module, in-memory or temporary inputs | `core-version`, `datfile-catalog-analysis`, `asphalt-duell-vehicle-resource-map`, `inventory-tool`, `mcr03-dat-read-trace` | C++ tests: nothing. Python tests: Python 3 |
| Synthetic binary-format: decoders fed with byte fixtures built by the test | `datfile-index`, `resource139-decoder`, `asphalt-duell-mesh-payload`, `asphalt-duell-record-chain`, `vehicle-resource-map-verifier`, `mcr06-visibility-resource-decoder` | C++ tests: nothing. Python tests: Python 3 |
| Graphics-free integration: runs a built executable, a tool entry point or a multi-module pipeline | `vehicle-render-data`, `vehicle-mesh-obj-export`, `datfile-catalog-cli`, `headless-runner-safety` | C++ tests: nothing. `datfile-catalog-cli`: Python 3. `headless-runner-safety`: Python 3, bash, Linux; it runs the runner with stub binaries (no Wine, no display) |
| Race session and navigation | `race-session`, `race-options`, `frontend-controls`, `frontend-navigation`, `frontend-compose` | Synthetic data in either preset |
| Native event loop | `native-drive-loop` | Dev preset with SDL's dummy video driver, synthetic world and a tick script |
| Deferred Versus HUD | `native-race-hud` | Dev preset with synthetic sprites and an in-memory canvas |
| Seeded CPU regression | [`versus-seed-regression`](docs/CI.md#seeded-versus-regression) | Synthetic course in either preset |
| Headless renderer | `native-renderer-smoke` | `dev` preset only: SDL3 3.2+, OpenGL (software via Mesa), `xvfb-run`. Without `xvfb-run` CMake warns and does not register the test |
| Canonical-asset dependent | `datfile-index-local-asset`, `record-chain-local-asset`, `mesh-payload-local-asset` (`extracted/asphalt-duell/datfile.dat`); `mcr06-canonical-appearance-validation` (that file, `original/asphalt-duell/AsphaltDuell.exe`, the viewer and `xvfb-run`; Linux, `dev` preset only) | Python 3 for the hash gate; skip with 77 when the files are absent |
| Saved original comparisons | `state-oracle-local-*` | Verified private captures and applicable canonical inputs. [Oracle procedure](docs/QA-HARNESS.md#differential-state-oracle). |
| Launching the original | none in CTest | Authorized, isolated Wine runs through `analysis/scripts/run-mcr03-wine.sh` (headless by default); see `docs/WORKFLOW.md` and `docs/MCR-06-APPEARANCE-VALIDATION.md` |
| Documentation | `docs-validation`, `docs-validator-unit`, `mcr06-stage-matrix-preservation` | Python 3; matrix safeguards use synthetic inputs and the tracked document, not historical raw reports |

The stage-matrix preservation tests protect marker ownership and manually
maintained text with deterministic fixtures. They do not replay the archived
MCR-06 report in normal CTest: its click logs lack event timestamps, and file
modification times are not reliable timing evidence. The fixed-option historical
replay test was removed: its byte-for-byte output depends on many ignored
sidecars and duplicates the synthetic ownership checks. The historical report and
its other trace evidence remain available locally; see the timing limitation in
[MCR-06 stage matrix](analysis/evidence/MCR-06-STAGE-MATRIX.md).

The `core` preset sets `MCR_BUILD_VIEWER=OFF`. It omits native viewer
and loop tests and keeps portable unit tests, local DAT checks and saved
reference comparisons. The full intro decode (`msd-local-asset`) runs in
`dev` and is disabled in `core`.

Run one category with `-R` (or exclude the asset tests with `-E`):

```sh
# Pure unit
ctest --preset dev -R '^(core-version|datfile-catalog-analysis|asphalt-duell-vehicle-resource-map|inventory-tool|mcr03-dat-read-trace)$' --output-on-failure
# Synthetic binary-format
ctest --preset dev -R '^(datfile-index|resource139-decoder|asphalt-duell-mesh-payload|asphalt-duell-record-chain|vehicle-resource-map-verifier|mcr06-visibility-resource-decoder)$' --output-on-failure
# Graphics-free integration
ctest --preset dev -R '^(vehicle-render-data|vehicle-mesh-obj-export|datfile-catalog-cli|headless-runner-safety)$' --output-on-failure
# Headless renderer (dev preset only)
ctest --preset dev -R '^native-renderer-smoke$' --output-on-failure
# Canonical-asset dependent (skipped without the local files)
ctest --preset dev -R 'local-asset$|canonical-appearance-validation$' --output-on-failure
# Documentation
ctest --preset dev -R '^docs-' --output-on-failure
# Everything except the canonical-asset tests
ctest --preset dev -E 'local-asset$|canonical-appearance-validation$' --output-on-failure
```

For the `core` preset, use `--preset core` with the same regexes; viewer-only
tests are then simply absent.

### Verifying without proprietary assets

This check points the two asset-path cache variables at paths that do not
exist, mirrors the `dev` preset options, and builds in a git-ignored directory:

```sh
cmake -S . -B build-noassets -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DMCR_BUILD_TESTS=ON -DMCR_BUILD_VIEWER=ON \
  -DMCR_DAT_ASSET=/nonexistent/datfile.dat -DMCR_EXE_ASSET=/nonexistent/AsphaltDuell.exe
cmake --build build-noassets
ctest --test-dir build-noassets --output-on-failure
```

The cache paths affect the [canonical asset checks](cmake/AssetTests.cmake).
Saved comparisons have their own inputs. Use a clean checkout without
local media or private traces to reproduce CI. List the registered tests with
`ctest --test-dir build-noassets -N`. Review the run in
`build-noassets/Testing/Temporary/LastTest.log`.

### Python tests

[PythonTests.cmake](cmake/PythonTests.cmake) and
[OracleTests.cmake](cmake/OracleTests.cmake) register individual checks.
Install NumPy for the synthetic image comparison checks. For broader
discovery, including additional MCR-06 tests, install Pillow and run
this from the repository root.

```sh
python3 -m unittest discover -s tests
```

A pass in any category establishes only what that category tests; see
`docs/COMPARISON.md` for what counts as fidelity evidence.
