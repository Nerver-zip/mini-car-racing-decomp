---
title: "Contributing to the Reconstruction"
summary: "PR requirements for analysis and implementation changes, plus the test categories and the exact command for each. Consult before opening or validating a PR."
category: guide
status: current
tags:
  - contributing
  - testing
  - workflow
---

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

The first implementation milestone is `docs/GOAL-00.md`.

## Test categories

All commands run from the repository root. Normal local verification needs no
proprietary assets: asset-dependent tests skip (exit code 77) when the
canonical files are absent. Run both presets before committing:

```sh
cmake --preset dev  && cmake --build --preset dev  && ctest --preset dev  --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
```

Select one category with `ctest --preset dev -R '<regex>' --output-on-failure`.

| Category | CTest names (`dev` preset) | Needs |
| --- | --- | --- |
| Pure unit | `core-version`, `datfile-catalog-analysis` | nothing |
| Synthetic binary-format | `datfile-index`, `resource139-decoder`, `asphalt-duell-mesh-payload`, `asphalt-duell-record-chain`, `asphalt-duell-vehicle-resource-map` | nothing |
| Graphics-free integration | `vehicle-render-data`, `vehicle-mesh-obj-export`, `inventory-tool`, `vehicle-resource-map-verifier`, `mcr06-visibility-resource-decoder`, `mcr03-dat-read-trace`, `datfile-catalog-cli`, `headless-runner-safety` | Python 3 (Pillow for some) |
| Headless renderer | `native-renderer-smoke` | SDL3, OpenGL software rendering, Xvfb (`dev` preset only) |
| Canonical-asset dependent | `datfile-index-local-asset`, `record-chain-local-asset`, `mesh-payload-local-asset`, `mcr06-canonical-appearance-validation` | local `datfile.dat` / executable at the ignored default paths; skip with 77 otherwise |
| Original-runtime comparison | none in CTest | authorized, isolated headless Wine runs via the `analysis/scripts/mcr03-*` / `run-mcr03-wine.sh` runner; see `docs/WORKFLOW.md` and `docs/MCR-06-APPEARANCE-VALIDATION.md` |
| Documentation | `docs-validation`, `docs-validator-unit` | Python 3 |

The `core` preset omits SDL3/OpenGL, so it runs the unit, format and
graphics-free groups only. Several `tests/test_mcr06_*.py` analysis-script
tests (picker geometry, sweep validation, race visibility, wheel geometry,
face metadata, runtime mesh-count audit) are not registered with CTest; run
one directly with `python3 tests/<file>.py`. Registering them is deferred
future work.

A pass in any category establishes only what that category tests; see
`docs/COMPARISON.md` for what counts as fidelity evidence.
