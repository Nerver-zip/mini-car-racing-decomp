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
    ├─ 256-byte (v1) / 512-byte (v2) telemetry stream ──▶ C:\qa-io\telemetry.bin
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

For menu exploration without the shim, `run-mcr03-wine.sh --drive` executes
click, key and capture lines appended to the run's `drive.cmd`
([mcr-frontend-drive.py](../analysis/scripts/mcr-frontend-drive.py),
[post-race evidence](../analysis/evidence/FRONTEND-POSTRACE.md)).

`--native-directplay` (opt-in, headless, game only, not with the QA shim) uses
a separate ignored prefix with hash-pinned DirectPlay files from the read-only
media, a loopback-only namespace with a broadcast route and private name
resolution. `--drive` adds `spawn NAME` and `raise NAME` for a second instance
([network evidence](../analysis/evidence/FRONTEND-NETWORK.md)). Native network
screens are covered by the `frontend-network*` scenarios.

## Quickstart commands

Build the PE32 shim and verify exports:

```sh
python3 analysis/qa_harness/build_shim.py
```

List presets and run a full batch comparison (`idle_start`, `straight_launch`,
`left_turn`, `chicane`, `brake_reverse`, `false_start`):

```sh
python3 analysis/scripts/mcr_qa_harness.py list-scenarios
python3 analysis/scripts/mcr_qa_harness.py compare \
  --scenario left_turn --course 0 --model 2 \
  --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/left-turn
```

Useful comparison flags:

- `--native-backend auto|original|mcr09`: `auto` uses `MCR-ORIGINAL-REPLAY 1 1`
  with `--drive --original-drive-replay` when supported, and falls back to
  `MCRTRACE,2,1` (`--legacy-drive-replay` or `--drive-replay`).
- `--allow-false-start`: permits comparing captures containing pre-green jump
  starts instead of failing closed (`false_start` preset sets
  `ALLOW_FALSE_START=1`).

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

## Post-HUD full-frame capture

The shim also captures the complete 640x480 presentation after `FUN_0043c390`
draws the race HUD. The fail-closed hook `hud_unlk` sits at the HUD unlock call
`0x43d45e` and writes `frames_full/frame_full_NNNNNN.ppm` before the unlock;
the pre-HUD 640x460 frames remain unchanged for renderer comparisons.
`capture-original` exports the full frames to `<out>/frames_full/*.png` and
lists them in `manifest.json` (`frames_full_png`, `frames_full_dir`).

Compare the native Time Trial full frame against those captures with:

```sh
python3 analysis/scripts/compare_mcr111_hud_frames.py \
  --original-run analysis/raw/qa-harness/hud-valid-start \
  --out-dir /tmp/opencode/hud-valid-compare --ticks 0,120,240,360
```

Pass `--start-stage 3` for retained traces whose first record is already green
(the bridge and lap-finish runs). Without it the HUD shadow session runs the
countdown that the trace does not contain, and the running-time field is 3.00 s
behind even though the other HUD elements match.

The script renders the native viewer at `--size 640 480` with
`--drive --time-trial --best-time-centis` (or `--profile <AsphaltDuell.ini>`
to read the persisted 200-entry tick table) from the retained original replay
(exact-tick trimmed replays), then reports full-frame, HUD top-left, minimap,
times, status-strip, health-slot and background-region metrics and writes
original/native/4x-difference triptychs. The background region is the
alignment control; a valid-start replay keeps it near-exact so HUD residuals
are not confused with camera differences. The original replay's countdown
phase is not stored in the trace, so runs whose QA capture skipped the frozen
countdown (the default non-`allow_false_start` path) are not valid for
lamp/timer comparisons; use an `allow_false_start` scenario for those.

### MCR-11.1 full-frame fixtures

Retained scenario files used by the MCR-11.1 comparison battery:

- `analysis/qa_harness/scenarios/hud_valid_start_full.json` and
  `hud_countdown_full.json` - static HUD, timer/lap/health, lamp stages.
- `false_start_full.json` / `false_start_banner_full.json` - false-start
  damage, destruction and the `False Start!` banner blink. The 6-tick banner
  run (`false-start-banner`) pins the on windows reported in
  [the MCR-11.1 evidence](../analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md).
- `destruction_dense_full.json` / `destruction_dump.json` - destruction
  flash/fireball/smoke frames and the particle-manager dump (the latter uses a
  research-only shim dump; it is not part of the default capture path).
- `bridge_c10_arrow_full.json` - course-10 round trip with full frames at the
  native visibility-run occlusion windows. The retained original frames show
  the car visibly present at those ticks, which is why the native arrow
  condition was tightened to full-body coverage.
- `c4_ramp_jump_full.json` - course-4 ramp/booster jump with full frames at
  takeoff, apex and landing for the airborne HUD/scene comparison.
- `c4_bounce_full.json` - course-4 ramp/deck-bounce run with full frames around
  the tick-2801 fatal landing, for the non-false-start destruction lifecycle.

The **default destruction fireball** is the real 25-frame `BM15` sprite bank in
DAT resource 357, decoded at startup by
`parse_bm15_sprite_bank`/`find_bm15_fire_bank`; the type-1 record's `+0x18`
byte selects the frame, drawn with the original 4-bit alpha blend. It measures
0.737..1.040 full-frame MAE (background/effect 1.83..2.77) on the dense
frames, better than the former fitted overlay. The fitted overlay
(`render::draw_explosion`) is only the missing-bank fallback.
`MCR_DESTRUCTION_TEXTURES=1` selects the experimental DAT 138 textured
destruction billboards; the fitted 2D overlay is the fallback because that
path compares worse on the dense destruction frames.
`MCR_DESTRUCTION_OBJECT_DUMP=<dir>` selects the historical object-map QA path,
loading `scene_frame_000040_<obj>_0.bin` arrays 5..13 and
`scene_atlas_000040.bin`; that path treated the 52-byte face records as 8-bit
maps, so it is superseded and retained only as a control.
`MCR_DESTRUCTION_MESHES=1` selects the static-mesh QA path: the five debris
meshes are decoded at runtime from the pinned executable
(`parse_asphalt_duell_destruction_meshes`), flat-shaded at the recovered
particle positions, and composited with the fitted flame.
`MCR_DESTRUCTION_MESH_SCALE` (default 0.002) and
`MCR_DESTRUCTION_MESH_DEPTH_SIGN` select the mesh scale and painter order.
`MCR_DESTRUCTION_FIREBALL=1` adds the recovered object-10 16-vertex sphere as a
soft radial fire gradient (`MCR_DESTRUCTION_FIREBALL_SCALE`,
`MCR_DESTRUCTION_FIREBALL_LIFT`); it measures 1.40..3.36 and remains a
diagnostic experiment.
When `--drive-capture-at` targets are present, the replay loop now renders
every tick so captures land on the requested tick instead of the next 30-tick
render boundary.
`MCR_DEBUG_SHADOW_STATE=1` prints the HUD shadow car pose/velocity after each
replay step (useful for the post-destruction respawn presentation).
`MCR_DEBUG_ARROW_DUMP=1` makes the native viewer print
`arrow tick=<n> visible=<0|1> centre=<x>,<y> pos=<x>,<y>,<z>` while replaying;
`MCR_DEBUG_HUD_FRAME_DUMP=<path>` writes the composited 640x480 frame,
`MCR_DEBUG_MINIMAP_MASK=<path>` writes the decoded course minimap coverage as
a PGM for coverage-masked anchor/blend tests, and
`MCR_DEBUG_FORCE_HEALTH=<n>` overrides the displayed health for isolated bar
comparisons. A scenario with `"scene_dump": true` sets `SCENE_DUMP=1` in the
shim config; the shim then writes the destruction scene-object table, object
records, frame-pointer targets and shared atlas to the ignored `qa-io`
directory at each captured tick (research-only, used for the destruction evidence). These are QA
aids only.

## Alignment, steering sign, and branch behavior

- `native_adapter.py` uses exact CLI flag regexes on `mcr_race_viewer --help` so
  the harness supports `MCR-10` (`--original-drive-replay` + the per-tick
  `OriginalVehicleState` CSV including `pos_z`/`vel_z`/`push_ticks` and
  `--legacy-drive --legacy-drive-replay`) as well
  as `MCR-09` (`--drive --drive-replay`). When reading `MCR-10` diagnostic CSVs,
  uncast `uint8_t grip_state` raw bytes (`\x00`/`\x01`) are normalized cleanly.
- **Steering sign:** Canonical `AsphaltDuell.exe` and `MCR-10`
  (`MCR-ORIGINAL-REPLAY 1 1`) use `-1.0 = left`, `+1.0 = right`, whereas legacy
  `MCR-09` (`MCRTRACE,2,1`) uses `+1.0 = left`, `-1.0 = right`.
  `telemetry.py` negates steering cleanly whenever translating between formats.
- **Countdown gating & false starts:** In `AsphaltDuell.exe`, `FUN_00420fb0`
  counts through stages `0..2` across `360` pre-green ticks before stage `3`
  lights green; `dinput_qa_shim.c` freezes injected driving keys during stages
  `0..2` across all race types unless `ALLOW_FALSE_START=1` is requested.
  `compare_runs()` fails closed on empty, truncated, non-contiguous, non-finite,
  or accidental false-start runs.
- Because `AsphaltDuell.exe` writes `QaTelemetryRecord` at the end of each
  unfrozen physics step starting at `sim_tick_index = 0` (`planar_vx/vy` at
  `car0+0x738/+0x740`), while `mcr_race_viewer` logs its first post-step CSV row
  at `tick = 1` (`vel_x/y`), `comparator.py` aligns
  `Original[sim_tick_index = k]` with `Native[tick = k + 1]` and matches
  `frame_<k>.ppm` against `native_<k+1>.ppm`.
- **Telemetry record semantics:** `capture-original` manifests record
  `telemetry_semantics`. Version `2` (the current shim) reads the green/red
  arrow booster push counter `car+0xa54` in the `0xfe` slot (formerly the
  coordinator lap total at `coord+0x41420`; the driver lap copy stays in
  `reserved0` at `car+0xac8`) and the dynamics vertical velocity `car+0x748`
  in the `vel_z` slot (the gravity block `0x408dbb` and the landing transform
  `0x40a439/0x40a4c4` read and write `+0x748`; pre-semantics-2 captures
  carried the decaying `+0x720` seed-triple member there). `compare_runs()`
  enforces the `vel_z` and `booster_push_ticks` channels only when the
  original manifest declares `telemetry_semantics >= 2`; earlier captures
  keep their recorded field meanings. The `vel_x`/`vel_y` slots still sample
  the decaying `car+0x710/+0x718` seed triple and are never compared.
- Because `native_drive_loop` (`trace_paced`) runs up to 30 ticks per rendered
  frame, `native_adapter.py` automatically runs a trimmed replay whenever a
  requested capture tick jumps past an exact boundary, ensuring 1-tick accuracy.

## Safety guarantees

- Original `AsphaltDuell.exe` and `datfile.dat` on the read-only ISO mount are
  never modified; SHA-256 checks run before and after every Wine session.
- All 15 `.text` hooks verify exact `e8 <rel32>` target bytes in Pass 1 before
  mutating any instruction in Pass 2 (`install_hooks_fail_closed`).
- All outputs under `analysis/raw/` remain Git-ignored.
- Unit tests cover the 256-byte v1 and 512-byte v2 binary codecs (the v2
  record appends the per-tick driver movement/slope inputs — slope
  magnitude/azimuth, gravity/mass factors, lateral threshold, slip, wall-drag
  and mini-push state — used by the MCR-10 course-4 bounce diagnosis),
  replay trim/conversion, PNG
  triptych math, interactive handshake, and runner isolation without requiring
  canonical game assets. `telemetry_semantics` 3 in a capture manifest marks
  v2 records; v1 captures parse unchanged.
