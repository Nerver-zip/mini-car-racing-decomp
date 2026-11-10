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

## Test categories

Run every command from the repository root. Normal local verification needs no
proprietary assets. Asset-dependent tests look for the canonical files at their
ignored default paths; when those files are absent they exit with code 77,
which CTest reports as *Skipped*. A present file that fails its hash or size
check fails the test instead of skipping.

Run both presets before committing, and the documentation check:

```sh
cmake --preset dev  && cmake --build --preset dev  && ctest --preset dev  --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py    # prints "documentation check passed"
```

CTest's "100% tests passed" line also counts *Skipped* tests, so read the
skipped list printed after the summary.

| Category | CTest tests (`dev` preset) | Needs |
| --- | --- | --- |
| Pure unit: one module, in-memory or temporary inputs | `core-version`, `datfile-catalog-analysis`, `asphalt-duell-vehicle-resource-map`, `inventory-tool`, `mcr03-dat-read-trace` | C++ tests: nothing. Python tests: Python 3 |
| Synthetic binary-format: decoders fed with byte fixtures built by the test | `datfile-index`, `resource139-decoder`, `asphalt-duell-mesh-payload`, `asphalt-duell-record-chain`, `vehicle-resource-map-verifier`, `mcr06-visibility-resource-decoder` | C++ tests: nothing. Python tests: Python 3 |
| Graphics-free integration: runs a built executable, a tool entry point or a multi-module pipeline | `vehicle-render-data`, `vehicle-mesh-obj-export`, `datfile-catalog-cli`, `headless-runner-safety` | C++ tests: nothing. `datfile-catalog-cli`: Python 3. `headless-runner-safety`: Python 3, bash, Linux; it runs the runner with stub binaries (no Wine, no display) |
| Headless renderer | `native-renderer-smoke` | `dev` preset only: SDL3 3.2+, OpenGL (software via Mesa), `xvfb-run`. Without `xvfb-run` CMake warns and does not register the test |
| Canonical-asset dependent | `datfile-index-local-asset`, `record-chain-local-asset`, `mesh-payload-local-asset` (`extracted/asphalt-duell/datfile.dat`); `mcr06-canonical-appearance-validation` (that file, `original/asphalt-duell/AsphaltDuell.exe`, the viewer and `xvfb-run`; Linux, `dev` preset only) | Python 3 for the hash gate; skip with 77 when the files are absent |
| Original-runtime comparison | none in CTest | Authorized, isolated Wine runs through `analysis/scripts/run-mcr03-wine.sh` (headless by default); see `docs/WORKFLOW.md` and `docs/MCR-06-APPEARANCE-VALIDATION.md` |
| Documentation | `docs-validation`, `docs-validator-unit`, `mcr06-stage-matrix-preservation` | Python 3; matrix safeguards use synthetic inputs and the tracked document, not historical raw reports |

The stage-matrix preservation tests protect marker ownership and manually
maintained text with deterministic fixtures. They do not replay the archived
MCR-06 report in normal CTest: its click logs lack event timestamps, and file
modification times are not reliable timing evidence. The fixed-option historical
replay test was removed: its byte-for-byte output depends on many ignored
sidecars and duplicates the synthetic ownership checks. The historical report and
its other trace evidence remain available locally; see the timing limitation in
[MCR-06 stage matrix](analysis/evidence/MCR-06-STAGE-MATRIX.md).

The `core` preset sets `MCR_BUILD_VIEWER=OFF`, so it omits
`native-renderer-smoke` and `mcr06-canonical-appearance-validation`. It still
registers the three `*-local-asset` tests (they skip without `datfile.dat`) and
the documentation tests.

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

Verified on Linux (Ninja, Xvfb): 22 tests, 18 passed, 4 skipped, 0 failed. The
skipped tests are `datfile-index-local-asset`, `record-chain-local-asset`,
`mesh-payload-local-asset` and `mcr06-canonical-appearance-validation`. The
same check with `-DMCR_BUILD_VIEWER=OFF` (the `core` shape) gives 20 tests: 17
passed, 3 skipped. When the canonical files are present, the four asset tests
run instead of skipping; that path was not exercised by this check.

### Python tests not registered with CTest

Six `tests/test_mcr06_*.py` files are not registered with CTest under any name.
(`tests/test_mcr06_visibility_decoder.py` is registered, as
`mcr06-visibility-resource-decoder`.) Run each directly from the repository
root. All six pass without local assets (75 tests in total). Five import Pillow
(`pip install Pillow`) and fail at import without it;
`test_mcr06_runtime_mesh_count_audit.py` does not need Pillow.

```sh
python3 tests/test_mcr06_picker_geometry.py
python3 tests/test_mcr06_picker_face_metadata.py
python3 tests/test_mcr06_picker_sweep_validation.py
python3 tests/test_mcr06_race_visibility.py
python3 tests/test_mcr06_race_wheel_geometry.py
python3 tests/test_mcr06_runtime_mesh_count_audit.py
```

Registering them with CTest is deferred future work.

A pass in any category establishes only what that category tests; see
`docs/COMPARISON.md` for what counts as fidelity evidence.
