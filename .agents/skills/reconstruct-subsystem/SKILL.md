---
name: reconstruct-subsystem
description: >-
  End-to-end reverse-engineering workflow for implementing or fixing an
  Asphalt Duell subsystem using static disassembly, Original QA capture, C++
  reconstruction, and fast cached differential verification.
---

# Reconstruct Subsystem With Differential QA

Follow this loop when fixing divergence bugs (physics, steering, shadows,
course height, collision, rendering) or implementing a new subsystem on any
feature branch.

## 1. Establish Static Evidence First

- Check `docs/HANDOFF.md`, `docs/FUNCTION_MAP.md`, and `analysis/evidence/` to see
  what RVAs and fields are already mapped on canonical `AsphaltDuell.exe`
  (`SHA-256 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`).
- Verify exact signedness, float/double width, shifts, and call context in
  disassembly (`objdump -d -M intel` or REA) before writing C++.

## 2. Establish an independent reference

For covered behavior, follow the [state oracle protocol](../../../docs/QA-HARNESS.md#differential-state-oracle).
Run the cached schema against the old and new producer. Use the first differing
field and its writer to drive investigation. Preserve failing comparisons.
Extend the schema, tests and reference repeat before claiming new coverage.
Record any unavailable check and keep private streams under ignored paths.
For multi-driver changes use the [suite](../../../analysis/qa_harness/oracle_suite.py)
and report the case count, first affected driver and phase. Distinguish
independent grid and prepared evidence. Check both the action and its
control, including zero-damage events and ordered RNG callers.
For the [first opponent](../../../docs/QA-HARNESS.md#recorded-versus-decisions),
compare new decisions offline while the recorded P1 inputs drive course 0.
Run the substitution control and the strict repeat. Report observation,
decision and downstream divergence separately.


- Pick or author a scenario targeting the failing behavior (or drive interactively
  with `agent-race-play` to capture edge cases). Driving scenarios gate inputs
  until green light (`countdown_stage >= 3`); use `--scenario false_start` (or
  `--allow-false-start` on `compare`) when intentionally probing jump starts.
- Run `capture-original` or `compare` with `--iso /mnt/asphalt` into an ignored
  directory under `analysis/raw/qa-harness/<topic>/`.
- Record which fields in `telemetry.csv` (`planar_vx`/`planar_vy` match world
  velocity `OriginalVehicleState.vel_x`/`vel_y`, while `vel_x..z` track camera
  smoothing) or pixels in `frames/frame_*.png` confirm the target behavior in
  the original game.
- Remember the steering sign convention: `Original` and `MCR-10`
  (`MCR-ORIGINAL-REPLAY 1 1`) use `-1.0 = left`, `+1.0 = right`, whereas legacy
  `MCR-09` (`MCRTRACE,2,1`) uses `+1.0 = left`, `-1.0 = right`.

## 3. Reconstruct in Portable C++

- Implement deterministic logic under `include/mcr/` and `src/` independent of
  SDL and direct filesystem I/O (per `AGENTS.md`).
- Add targeted unit/regression tests covering the new invariant.

## 4. Fast Iterate With Cached Differential Compare

- Rebuild `mcr_race_viewer` and re-run `compare` with `--original-run` (no Wine,
  typically under 5 seconds):

  ```sh
  cmake --build --preset dev -j
  python3 analysis/scripts/mcr_qa_harness.py compare \
    --original-run analysis/raw/qa-harness/<topic>/original \
    --out-dir analysis/raw/qa-harness/<topic>/recheck
  ```

- Read `recheck/diff_report.md` for `first_relative_divergence` /
  `first_raw_divergence` and inspect `recheck/triptychs/triptych_*.png` via
  `read_file`.

## 5. Close Out Cleanly

- Record exact observed RVAs, hashes, commands, and remaining discrepancies in an
  evidence note under `analysis/evidence/` and update `docs/FUNCTION_MAP.md` and
  `docs/COMPARISON.md` as appropriate.
- Validate locally before committing or pushing: `dev` build + `ctest`, `core`
  build + `ctest`, `python3 -m unittest discover -s tests -p 'test_*.py'`, and
  `python3 analysis/scripts/check_docs.py`.

See also [docs/WORKFLOW.md](../../../docs/WORKFLOW.md) and
[docs/QA-HARNESS.md](../../../docs/QA-HARNESS.md).
