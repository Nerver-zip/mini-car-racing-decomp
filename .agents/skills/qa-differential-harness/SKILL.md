---
name: qa-differential-harness
description: >-
  Run deterministic Original-vs-Native differential comparisons for Asphalt
  Duell using the PE32 dinput.dll QA shim, 512-byte v2 telemetry stream, pre-HUD
  RGB565 frames, and fast cached Native replay.
---

# Original vs Native Differential QA Harness

Use `analysis/scripts/mcr_qa_harness.py` when you need deterministic ground truth
from canonical `AsphaltDuell.exe` (`SHA-256 75df2508...`) or side-by-side
telemetry and visual diffs against `mcr_race_viewer`.

## Simulation state

Use the [state oracle protocol](../../../docs/QA-HARNESS.md#differential-state-oracle)
for behavior changes. Build `mcr_state_oracle` with the core preset and use
`oracle --schema` to identify the current fields. Use `oracle --original-run DIR
--json` for an existing ORC1 stream. Check status and the first differing bits
even for bounded passes. Use `--repeat-run SECOND_DIR` for an independent
strict repeat. The prepared Fun adapter and single-step RNG check have
different scopes. Never substitute a cached visual diff for state coverage.

For a batch, build the full preset and run
`python3 analysis/scripts/mcr_qa_harness.py oracle-suite --profile synthetic`.
Use `--profile cached --case n1 --case n1-control` to diagnose the
independent two-driver path. A filtered result cannot certify a candidate.
See [Fun capture v2](../../../docs/QA-HARNESS.md#fun-capture-v2) for capture
and repeat commands. Require the original manifest and runner logs.
An invalid or missing reference must remain visible in the report.
For shared state, check `n3-busy`, `n3-persistent`, `n3-retarget` and
`n4-keep`. Inspect slot order, the collector and both RNG streams.
Use the local Unicorn environment for the complete cached suite.
Require the unfiltered `--profile certification --json` report to have
`certified=true` on the candidate commit before the opponent handoff.
Report the selected count, denominator, skips and matrix rows.

## Viewer prerequisites

- Built shim DLL (`analysis/raw/qa-harness/bin/dinput.dll` via `clang`,
  `llvm-dlltool`, `lld-link` — auto-built if missing).
- Built native viewer (`cmake --preset dev && cmake --build --preset dev`).
- Read-only canonical ISO mount (e.g. `/mnt/asphalt`) only when capturing a new
  Original run; re-testing Native changes against a cached Original run needs no
  ISO and no Wine.

## Standard Commands

1. List built-in scenarios (`idle_start`, `straight_launch`, `left_turn`,
   `chicane`, `brake_reverse`, `false_start`):

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py list-scenarios
   ```

2. Full end-to-end Original + Native comparison:

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py compare \
     --scenario left_turn \
     --course 0 --model 2 \
     --iso /mnt/asphalt \
     --out-dir analysis/raw/qa-harness/left-turn-check
   ```

   Options:
   - `--native-backend auto|original|mcr09` (`auto` prefers `MCR-10` `--original-drive-replay` when supported and otherwise runs `--legacy-drive-replay` or `--drive-replay`).
   - `--allow-false-start` permits comparing jump-start captures instead of failing closed.

3. Fast (`< 5s`) iterate-and-recompare loop after editing C++ simulation/render
   code (reuses cached `original/` telemetry and `.ppm` frames without launching
   Wine):

   ```sh
   cmake --build --preset dev --target mcr_race_viewer
   python3 analysis/scripts/mcr_qa_harness.py compare \
     --original-run analysis/raw/qa-harness/left-turn-check/original \
     --out-dir analysis/raw/qa-harness/left-turn-recheck
   ```

4. Original-only capture (exports `telemetry.csv`, `telemetry.jsonl`,
   `replay.mcrtrace`, `original_replay.mcrtrace`, `manifest.json`, and
   `frames/frame_*.png`):

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py capture-original \
     --scenario chicane --course 0 --model 2 \
     --iso /mnt/asphalt --out-dir analysis/raw/qa-harness/chicane-orig
   ```

## Inspecting Results

Always read generated outputs before making claims:

- `<out_dir>/original/qa-io/shim.log`: must contain `verified QA hooks on canonical AsphaltDuell.exe`.
- `<out_dir>/diff_report.md` and `<out_dir>/diff_report.json`: check
  `original_run_status` (`valid_drive` vs `false_start`), `native_mode`,
  `native_schema` (`original_vehicle_state` vs `mcr09_vehicle_state`),
  `first_raw_divergence`, `first_relative_divergence`, and `max_abs`.
- `<out_dir>/triptychs/triptych_*.png`: inspect visually with `read_file` to
  check layout (`Original | Native | 4x AbsDiff`), shading, shadows, and orientation.
- Steering sign convention: `Original` and `MCR-10` (`MCR-ORIGINAL-REPLAY 1 1`)
  use `-1.0 = left, +1.0 = right`; legacy `MCR-09` (`MCRTRACE,2,1`) uses
  `+1.0 = left, -1.0 = right`.

## Safety & Invariants

- Never commit files under `analysis/raw/` (logs, DLLs, telemetry, frames).
- The runner mounts `qa-io` read-write only inside `bwrap --unshare-net` on an
  isolated `Xvfb` display and restores `syswow64/dinput.dll` on exit.

## References

- [Telemetry binary schema](references/TELEMETRY-SCHEMA.md)
- [Harness architecture guide](../../../docs/QA-HARNESS.md)
- [Verification evidence note](../../../analysis/evidence/QA-DIFFERENTIAL-HARNESS.md)
