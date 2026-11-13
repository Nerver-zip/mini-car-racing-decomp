---
title: "MCR-10 Original-Runtime Telemetry and Comparison"
summary: "Diagnosis of MCR-09 GDB failures, non-invasive process_vm_readv telemetry probe, and Course A1 Row 2 vs Row 1 original-runtime measurements."
category: evidence
status: current
tags:
  - mcr-10
  - runtime
  - wine
  - telemetry
---

# MCR-10 original-runtime telemetry and comparison

## Reference identity and isolation

- `AsphaltDuell.exe` SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- All runs used the repository's isolated `Xvfb` + `bwrap --unshare-net` + dedicated Wine prefix runner (`analysis/scripts/run-mcr03-wine.sh`) with read-only ISO media.

## Diagnosis of MCR-09 debugger failures

1. **GDB 18.1 `finish_step_over` assertion abort (`20261112T045158Z-643441`):** `winedbg --gdbproxy` does not support target-side conditional breakpoints, causing host GDB to single-step over `0x42027b` 720+ times/s across Wine's multi-threaded audio/timer threads until concurrent signals violated GDB's `trap_expected` invariant.
2. **WoW64 `hbreak` non-triggering (`20261112T161802Z-1014452`, `20261112T205611Z-1193318`):** 32-bit `WOW64_CONTEXT` debug registers (`Dr0`–`Dr7`) are not propagated by Wine's 64-bit Unix backend to host Linux CPU debug registers.
3. **Menu navigation timeouts (`20261112T124003Z-857834`, `20261112T125827Z-869508`):** Car confirmation is at `(438, 432)` (second 92) followed by race start at `(443, 449)` (second 103).

## Non-invasive `process_vm_readv` telemetry probe

Because the Python probe is an ancestor of `run-mcr03-wine.sh -> bwrap -> wine`, Linux `yama.ptrace_scope = 1` permits direct `process_vm_readv` memory reads without ptrace, breakpoints, or thread interruption. Scanning for the coordinator vtable `0x0045CED0` on the main thread stack located the coordinator (`0x001F715C`) and player `car[0]` at `coordinator + 0x234B8` (`0x0021A614`), sampled at 100 Hz.

## Course A1 Row 2 vs Row 1 comparison

Both runs executed an identical 6-phase Win32 `SendInput` sequence after the race-start gate (300 ms idle, 1,600 ms Up, 500 ms coast, 1,600 ms Up+Left, 1,600 ms Up+Right, 3,900 ms Down), summarized with `python3 analysis/scripts/analyze_mcr10_telemetry.py`:

| Metric | Row 2 (`Straßenkreuzer`, DAT 261) | Row 1 (`Kleinwagen`, DAT 279) |
| --- | --- | --- |
| Samples captured | `5,031` (ticks `0..6131`) | `5,052` (ticks `0..6141`) |
| Integration divisor (`+0x8b8`) | `120` (all samples) | `120` (all samples) |
| Initial moving pose (`pos_x, pos_y, pos_z`) | `(-0.0215, -2.4998, 0.0)` | `(-0.0215, -2.4713, 0.0)` |
| Initial heading (`+0x770`) | `1.570796327` rad | `1.570796327` rad |
| Median straight launch accel | `2.2466` u/s² | `2.5892` u/s² (+15.2%) |
| Peak forward speed (`+0x730`) | `2.5829` u/s | `2.3756` u/s |
| Minimum speed (reverse skid under turn) | `-0.3943` u/s | `-0.7155` u/s (+81.5% more negative slip) |
| Final heading | `3.7306` rad | `3.7306` rad |

## Native vs. original differential comparison (`analysis/scripts/differential_physics_report.py`)

Replaying the asynchronous ~60–100 Hz `process_vm_readv` input streams from `mcr10_telemetry_flash2_row2_drift_collision.json` (Model 2, `Straßenkreuzer`) and `mcr10_telemetry_flash2_row0_micro.json` (Model 0, `Micro`) through `mcr_original_differential_tests --dump-sim-csv`:

| Trace / Phase | Horizon (ticks) | Matched samples | `pos_x` RMSE | `pos_y` RMSE | `speed` RMSE | `heading_rad` RMSE | `grip` agreement |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Row 2 (`Straßenkreuzer`) — launch (`launch_200`) | 200 | 92 | `3.94e-09` | `0.0129` | `0.0108` | `3.00e-09` | `100.0%` |
| Row 2 (`Straßenkreuzer`) — drift + collision (`full_500`) | 498 | 245 | `0.0807` | `0.6012` | `0.5601` | `0.6123` | `80.0%` |
| Row 0 (`Micro`) — launch (`launch_200`) | 200 | 99 | `1.23e-09` | `0.0121` | `0.0223` | `3.00e-09` | `100.0%` |
| Row 0 (`Micro`) — drift + collision (`full_500`) | 500 | 276 | `0.0824` | `0.7613` | `0.6653` | `0.4091` | `90.6%` |

- **Launch phase (`launch_200`):** Tight quantitative agreement across both models (`pos_y` RMSE ~`0.012`–`0.013`, `speed` RMSE ~`0.011`–`0.022` u/s, `100%` grip agreement).
- **Drift + barrier collision (`full_500`):** Residual divergence stems from ~50% polling sample gaps in the open-loop `process_vm_readv` input stream (missing exact 6-tick input edge timings) and post-bounce angle sensitivity at barrier impacts.
- **Course 11 (`C2`) ramp traversal (`original-differential-local-asset`):** Verified non-zero 3D ramp climbing (`f0_slope_mag=0.1252`, `z_range=[2.4873, 2.5000]`, `max_pitch=0.1245` rad).

Raw telemetry JSONs and logs remain under ignored `analysis/raw/`.
