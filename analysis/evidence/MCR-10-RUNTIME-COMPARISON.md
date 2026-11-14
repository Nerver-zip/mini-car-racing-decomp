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

The Row 2 and Row 1 captures were scheduled with the same nominal 6-phase
Win32 `SendInput` sequence after the race-start gate (300 ms idle, 1,600 ms Up,
500 ms coast, 1,600 ms Up+Left, 1,600 ms Up+Right, 3,900 ms Down). Their
sampled control-field sequences differ, and equivalence at the six-tick input
sampling boundary is unverified. The per-model differences below are
descriptive, not controlled vehicle-attribute comparisons. The analyzer now
records observed input-change brackets without assigning an unobserved
application tick.

| Metric | Row 2 (`Straßenkreuzer`, DAT 261) | Row 1 (`Kleinwagen`, DAT 279) |
| --- | --- | --- |
| Samples captured | `5,031` (ticks `0..6131`) | `5,052` (ticks `0..6141`) |
| Integration divisor (`+0x8b8`) | `120` (all samples) | `120` (all samples) |
| Initial moving pose (`pos_x, pos_y, pos_z`) | `(-0.0215, -2.4998, 0.0)` | `(-0.0215, -2.4713, 0.0)` |
| Initial heading (`+0x770`) | `1.570796327` rad | `1.570796327` rad |
| Median sampled straight launch accel | `2.2466` u/s² | `2.5892` u/s² |
| Peak forward speed (`+0x730`) | `2.5829` u/s | `2.3756` u/s |
| Minimum signed speed (`+0x730`) | `-0.3943` u/s | `-0.7155` u/s |
| Final heading | `3.7306` rad | `3.7306` rad |

### Observed input timing and sequence differences

`analyze_mcr10_telemetry.py` brackets a sampled control-field change between
the last sample with the old `(throttle, steering)` pair and the first sample
with the new pair. It reports the coordinator tick at both observations and
their host-time interval. These brackets constrain when the fields changed
between polls; they do not establish the exact 120 Hz integration tick that
consumed each input. Across adjacent samples, the median tick gap is 1, but
some pairs repeat a tick and others skip multiple ticks:

| Trace | Raw SHA-256 | Sample pairs | Same-tick pairs | Gaps of 2+ ticks | Maximum gap | Observed control changes |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Baseline Row 2 (`mcr10_telemetry_baseline_row2.json`) | `b8439dc6c3ac6b31036ae6351cc932ed7a4d55c22f32c46d90050f28378256f6` | 5,030 | 407 | 1,314 (26.1%) | 12 ticks | 6 |
| Comparison Row 1 (`mcr10_telemetry_comparison_row1_row1.json`) | `b0c6b86031dd74400ae42bef6aa189d5753cdb39cfcdb9cd49b2ad1758673a11` | 5,051 | 443 | 1,288 (25.5%) | 18 ticks | 7 |
| Flash2 Row 2 (`mcr10_telemetry_flash2_row2_drift_collision.json`) | `e465d9a51840253d51f04b9d2fdcb1bfe5993819adb29e9bc2a816daaad2f785` | 6,832 | 2,330 | 2,333 (34.1%) | 16 ticks | 8 |
| Flash2 Row 0 (`mcr10_telemetry_flash2_row0_micro.json`) | `be014919541dac0510b310114b890bd47d49347d60d55e62be2e710d64f40956` | 6,857 | 2,134 | 2,325 (33.9%) | 18 ticks | 6 |

For the nominal Row 2/Row 1 comparison, the sampled controls show a direct
Up+Left to Up+Right change in Row 2 between ticks 2549 and 2550. Row 1 first
changes from Up+Left to Up-only between ticks 2561 and 2562, then to Up+Right
between ticks 2567 and 2568. Their sampled field histories differ, while the
applied six-tick turn sequence remains unverified. In the flash2 traces used for the native differential report,
Row 2 similarly shows Up+Left to Up-only at tick 2988, then Up+Right by tick
2996; Row 0 shows a direct Up+Left to Up+Right change between ticks 2837 and
2840. These are sampled-field observations, not ground-truth input edges.

Reproduce the transition brackets and gap counts for the four retained streams:

```sh
python3 analysis/scripts/analyze_mcr10_telemetry.py \
  analysis/raw/mcr10_telemetry_baseline_row2.json \
  analysis/raw/mcr10_telemetry_comparison_row1_row1.json \
  analysis/raw/mcr10_telemetry_flash2_row2_drift_collision.json \
  analysis/raw/mcr10_telemetry_flash2_row0_micro.json
python3 analysis/scripts/test_analyze_mcr10_telemetry.py
```

## Native vs. original differential comparison (`analysis/scripts/differential_physics_report.py`)

Replaying the asynchronous `process_vm_readv` streams from
`mcr10_telemetry_flash2_row2_drift_collision.json` (Model 2,
`Straßenkreuzer`) and `mcr10_telemetry_flash2_row0_micro.json` (Model 0,
`Micro`) through `mcr_original_differential_tests --dump-sim-csv`:

`differential_physics_report.py` estimates the launch tick by backing up at
most three ticks from the first moving sample, fills missing ticks by holding
the last observed controls, then compares only ticks with telemetry. The
results below are exploratory under that reconstruction. The two recorded
control-field sequences differ, and neither trace records the exact input
sample consumed at each six-tick controller boundary.

| Trace / Phase | Horizon (ticks) | Matched samples | `pos_x` RMSE | `pos_y` RMSE | `speed` RMSE | `heading_rad` RMSE | `grip` agreement |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Row 2 (`Straßenkreuzer`) — launch (`launch_200`) | 200 | 92 | `3.94e-09` | `0.0129` | `0.0108` | `3.00e-09` | `100.0%` |
| Row 2 (`Straßenkreuzer`) — first 500 ticks (`full_500`) | 498 | 245 | `0.0807` | `0.6012` | `0.5601` | `0.6123` | `80.0%` |
| Row 0 (`Micro`) — launch (`launch_200`) | 200 | 99 | `1.23e-09` | `0.0121` | `0.0223` | `3.00e-09` | `100.0%` |
| Row 0 (`Micro`) — first 500 ticks (`full_500`) | 500 | 276 | `0.0824` | `0.7613` | `0.6653` | `0.4091` | `90.6%` |

- **Launch phase (`launch_200`):** The hold-last replay has low error over this short interval (`pos_y` RMSE ~`0.012`–`0.013`, `speed` RMSE ~`0.011`–`0.022` u/s, `100%` sampled grip agreement). The start tick and applied input edges remain estimated, so this is not a matched-input parity pass.
- **First 500 ticks (`full_500`):** Position RMSE reaches `0.60–0.76` units and heading RMSE `0.41–0.61` rad under the hold-last replay. The trace files have no collision-event field, and their sampled control transitions differ; collision attribution and the source of divergence remain unresolved.
- **Course 11 (`C2`) ramp traversal (`original-differential-local-asset`):** The native asset simulation reports non-zero 3D height and attitude changes (`f0_slope_mag=0.1252`, `z_range=[2.4873, 2.5000]`, `max_pitch=0.1245` rad). The strengthened test reports grounded/triangle-contact on all 600 steps and zero `pos_z`-to-`ground_z` error while grounded. Original ramp and wheel-contact parity remain unverified. Reproduce with `build/dev/mcr_original_differential_tests extracted/asphalt-duell/datfile.dat`.

## Telemetry-seeded constant-control windows

`seeded_plateau_differential.py` starts the native replay from one retained
sample's position, velocity, heading, forward vector, grip/airborne values when
present, and global tick. It then holds the sampled controls for a short window
and compares only later telemetry ticks. The windows below contain no sampled
control-field transition. Since the process-memory polls are asynchronous, a
control pulse between samples cannot be excluded. The native seed also defaults
unrecorded pitch, roll, recovery timer, face flags, and surface state; the seed
sample is treated as the post-state at its recorded tick.

| Trace / window | Model | Matched samples | Largest observed poll gap | `pos_y` RMSE | Speed RMSE | Heading RMSE | Grip agreement |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Baseline Row 2, tick 2121 + 48 throttle ticks | 2 | 37 | 2 ticks | `0.00675` | `0.01630` | `3.0e-9` rad | unavailable |
| Flash2 Row 0, tick 2411 + 45 throttle ticks | 0 | 32 | 4 ticks | `0.01407` | `0.01461` | `3.0e-9` rad | `100%` |
| Flash2 Row 2, tick 2561 + 45 throttle ticks | 2 | 17 | 6 ticks | `0.00441` | `0.01171` | `3.0e-9` rad | `100%` |
| Flash2 Row 0, tick 2650 + 40 Up+Left ticks | 0 | 22 | 6 ticks | `0.04203` | `0.00845` | `0.2873` rad | `0%` |

In the final row, all 22 matched original samples remain grip state 1, while
all 22 native samples are sliding. The original trace's sampled grip later
changes during the turn, but not within the compared window. This is a concrete
failure of this seeded turn-replay hypothesis. The control-application tick and
missing dynamic state remain unresolved, so it does not isolate the physics
formula or establish a general steering-parity result. Acceleration windows
show close short-horizon position and speed agreement under the same stated
limits; they are corroboration, not a pass for original/native parity.

Reproduce after building the diagnostic target:

```sh
cmake --build --preset dev --target mcr_original_differential_tests
python3 analysis/scripts/seeded_plateau_differential.py
```

The diagnostic emits JSON metrics and deliberately does not apply a tolerance
or convert a sampled-window result into a parity verdict.

Raw telemetry JSONs and logs remain under ignored `analysis/raw/`.
