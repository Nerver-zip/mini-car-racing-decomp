---
title: "Original vs Native Differential QA Harness"
summary: "Architecture, PE32 dinput.dll shim design, 120 Hz telemetry/frame capture, batch scenarios, interactive agent play, and fast cached comparison workflow."
category: guide
status: current
tags:
  - qa-harness
  - workflow
  - runtime
  - native-viewer
---

# Original vs Native differential QA harness

The differential QA harness lets engineers and local agents run reproducible
120 Hz driving scenarios or interactive chunked play sessions in canonical
`AsphaltDuell.exe` inside the isolated Wine/Xvfb runner, then compare every
tick and pre-HUD frame against native `mcr_race_viewer`.

## Design overview

```text
  scenario / interactive step ──▶ C:\qa-io\config.txt + step_cmd.txt
                                         │
                                         ▼
  AsphaltDuell.exe (bwrap + Xvfb + dinput.dll QA shim)
    ├─ 15 fail-closed call rel32 hooks in .text (0x41f103..0x4218c8)
    ├─ deterministic 120 Hz virtual clock (no wall-time drift/catch-up)
    ├─ COM IDirectInputDevice::GetDeviceState keyboard injection
    ├─ 256-byte telemetry stream ──▶ C:\qa-io\telemetry.bin
    └─ pre-HUD RGB565 frames     ──▶ C:\qa-io\frames\frame_NNNNNN.ppm
                                         │
                                         ▼
  analysis/scripts/mcr_qa_harness.py
    ├─ exports CSV / JSONL / replay.mcrtrace / PNG frames
    ├─ runs headless mcr_race_viewer (--drive-replay or --original-drive-replay)
    └─ aligns ticks, detects first divergence, writes diff_report.{json,md} & PNG triptychs
```

## Components

- **PE32 shim & builder:** [dinput_qa_shim.c](../analysis/qa_harness/shim/dinput_qa_shim.c),
  [qa_telemetry.h](../analysis/qa_harness/shim/qa_telemetry.h),
  [build_shim.py](../analysis/qa_harness/build_shim.py) (compiled freestanding via
  `clang --target=i686-pc-windows-msvc`, `llvm-dlltool`, and `lld-link` into
  ignored `analysis/raw/qa-harness/bin/dinput.dll`).
- **Isolated runner integration:** [run-mcr03-wine.sh](../analysis/scripts/run-mcr03-wine.sh)
  (`--qa-shim-config`, `--qa-io-dir`, read-write `--bind` only on `drive_c/qa-io`,
  post-`wineboot` `syswow64/dinput.dll` swap with `WINEDLLOVERRIDES=dinput=n`,
  and mandatory `EXIT` trap restoration) and
  [mcr03-headless-session.sh](../analysis/scripts/mcr03-headless-session.sh).
- **Python harness package:** [telemetry.py](../analysis/qa_harness/telemetry.py),
  [scenario.py](../analysis/qa_harness/scenario.py),
  [native_adapter.py](../analysis/qa_harness/native_adapter.py),
  [comparator.py](../analysis/qa_harness/comparator.py), and
  [interactive.py](../analysis/qa_harness/interactive.py), driven by
  [mcr_qa_harness.py](../analysis/scripts/mcr_qa_harness.py).
- **Local agent skills:** [qa-differential-harness](../.agents/skills/qa-differential-harness/SKILL.md),
  [agent-race-play](../.agents/skills/agent-race-play/SKILL.md), and
  [reconstruct-subsystem](../.agents/skills/reconstruct-subsystem/SKILL.md),
  mirrored under `.claude/skills/`.

## Quickstart commands

Build the PE32 shim and verify exports:

```sh
python3 analysis/qa_harness/build_shim.py
```

List presets and run a full batch comparison (`idle_start`, `straight_launch`,
`left_turn`, `chicane`, `brake_reverse`):

```sh
python3 analysis/scripts/mcr_qa_harness.py list-scenarios
python3 analysis/scripts/mcr_qa_harness.py compare \
  --scenario left_turn --course 0 --model 2 \
  --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/left-turn
```

Iterate rapidly after C++ changes without re-running Wine (reuses cached
`original/` telemetry and frames):

```sh
cmake --build --preset dev --target mcr_race_viewer
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/left-turn/original \
  --out-dir analysis/raw/qa-harness/left-turn-recheck
```

Interactive agent play (keeps Wine paused cleanly between steps with virtual clock
frozen until `play stop` restores the prefix):

```sh
python3 analysis/scripts/mcr_qa_harness.py play start \
  --session-dir analysis/raw/qa-harness/play --course 0 --model 2 --iso /mnt/asphalt
python3 analysis/scripts/mcr_qa_harness.py play step \
  --session-dir analysis/raw/qa-harness/play --ticks 60 --keys up,left --compare-native
python3 analysis/scripts/mcr_qa_harness.py play stop \
  --session-dir analysis/raw/qa-harness/play
```

## Alignment and branch behavior

- `native_adapter.py` probes `mcr_race_viewer --help` so the harness works both
  on `main` (`mcr09-drive-replay` via `--drive --drive-replay`, A1 `VehicleState`
  starting at `(0,0)`) and on branches that add `--original-drive-replay`.
- Because `AsphaltDuell.exe` writes `QaTelemetryRecord` at the end of each
  unfrozen physics step starting at `sim_tick_index = 0`, while `mcr_race_viewer`
  logs its first post-step CSV row at `tick = 1`, `comparator.py` aligns
  `Original[sim_tick_index = k]` with `Native[tick = k + 1]` and matches
  `frame_<k>.ppm` against `native_<k+1>.ppm`.
- Because `native_drive_loop` (`trace_paced`) runs up to 30 ticks per rendered
  frame, `native_adapter.py` automatically runs a trimmed replay whenever a
  requested capture tick jumps past an exact boundary, ensuring 1-tick accuracy.

## Safety guarantees

- Original `AsphaltDuell.exe` and `datfile.dat` on the read-only ISO mount are
  never modified; SHA-256 checks run before and after every Wine session.
- All 15 `.text` hooks verify exact `e8 <rel32>` target bytes in Pass 1 before
  mutating any instruction in Pass 2 (`install_hooks_fail_closed`).
- All outputs under `analysis/raw/` remain Git-ignored.
- Unit tests cover the 256-byte binary codec, replay trim/conversion, PNG
  triptych math, interactive handshake, and runner isolation without requiring
  canonical game assets.
