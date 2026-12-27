---
title: "Live track review harness"
summary: "Opt-in read-only telemetry, anomaly detection, lossless input recording, file IPC, voice-latency feedback correlation, and headless replay verification for reviewing the Experimental League tracks."
category: guide
status: current
tags:
  - experimental-league
  - tooling
  - review
  - telemetry
  - replay
---

# Live track review harness

An opt-in, strictly read-only harness for driving the Experimental League
tracks while talking naturally in **Antigravity Voice Mode**. The game does not
capture audio; instead it records structured telemetry, anomalies, lossless input
transitions, and rolling frames in the background so Antigravity can pin each
spoken comment to the exact track coordinate `(u, v)`, tick, and visual frame —
and later replay the exact attempt headlessly to verify track fixes.

## Architecture

1. **Portable C++ observer (`include/mcr/app/review_telemetry.hpp`, `src/app/review_telemetry.cpp`)**
   - Built into `mcr_race_session` (no SDL, OpenGL, or audio dependencies).
   - `review_world_to_uv()` matches Track Studio's exact `(u, v)` projection.
   - `review_surface_name()` decodes Experimental League surface codes (`ice`,
     `mud`, `grip`, `rough`, `barrier`, `road`).
   - `ReviewAnomalyDetector` tracks every 120 Hz tick and emits debounced events
     (`countdown_green`, `lap_complete`, `crash_destroyed`, `respawn`,
     `big_air`, `landing_jerk`, `hard_wall_hit`, `wrong_way_start/end`,
     `illegal_shortcut_start/end`, `prolonged_occlusion`, `stall_or_stuck`,
     `surface_change`, `seam_crossed`).
   - `ReviewInputTransition` persists exact IEEE-754 float bits (`sb`, `hb`) for
     lossless replay of both keyboard and analog gamepad driving.
   - `ReviewSession` writes atomic `live_state.json`, per-attempt JSONL streams,
     and polls `commands/req_*.json` for file-based IPC (`ping`, `snapshot`,
     `bookmark`).
   - Strictly read-only: never mutates vehicle state, RNG, or simulation pools.

2. **Non-blocking frame capture (`src/app/race/review_capture.{hpp,cpp}`)**
   - Background writer thread with a bounded queue of two frames.
   - Writes binary PPM (`P6`) in a single buffer via atomic rename; downscales
     periodic rolling frames by 2× when width > 960.
   - Drops periodic ring frames under backpressure instead of stalling the game.
   - Menu IPC snapshots write `.bmp` via the existing SDL/OpenGL capture path.
   - Press **`F9`** during a race to drop a manual bookmark and freeze a snapshot.

3. **Headless deterministic replay (`tools/review_replay.cpp` → `mcr_review_replay`)**
   - Replays any recorded attempt using `meta.json` (`start_sim_tick`, `model`,
     `variant`, `laps`, `seams`) and `inputs.jsonl` without a window or GPU.
   - Verifies exact `initial_state_digest` and `final_state_digest` reproduction
     against the recorded attempt (including restarted attempts with non-zero
     `start_sim_tick`).
   - Re-runs `ShortcutWarnings`, visibility occlusion checks, and
     `ReviewAnomalyDetector` against either the original or a rebuilt `.course`.

4. **Python orchestrator (`analysis/review_harness/`, `analysis/scripts/mcr_track_review.py`)**
   - Loads the catalogue and baseline metrics from
     `analysis/evidence/experimental-league/` and `league.json`.
   - Resolves spoken feedback with `auto` voice-latency anchoring: unconsumed
     `F9` bookmark → PT/EN keyword match against recent anomalies → pause tick →
     post-race summary → 3 s voice reaction offset.
   - Converts kept frames from `.ppm`/`.bmp` to persistent PNGs under
     `evidence/FB-NNNN/` alongside `window.json` (±5 s telemetry & events).
   - Stores notes in an append-only `feedback.jsonl` ledger with update/delete
     support, ratings in `track_reviews.json`, and generates `REVIEW_REPORT.md`,
     `BACKLOG.md`, and `backlog.json`.

## Output layout (`out/track-reviews/<session>/`, git-ignored)

| Path | Contents |
| --- | --- |
| `session.json` | Active session configuration and schema version |
| `live_state.json` | Atomic ~10 Hz snapshot of phase, menu/track, latest sample, summary, and recent events |
| `attempts/attempt_NNNN_<id>/meta.json` | Track, car, display, `course_sha256`, `start_sim_tick`, digests, outcome, summary |
| `attempts/attempt_NNNN_<id>/telemetry.jsonl` | Subsampled 20 Hz telemetry (configurable via `MCR_REVIEW_TELEMETRY_STRIDE`) |
| `attempts/attempt_NNNN_<id>/events.jsonl` | All 120 Hz anomaly, pause, and `F9` bookmark events |
| `attempts/attempt_NNNN_<id>/inputs.jsonl` | Lossless input transitions with exact float bit patterns |
| `attempts/attempt_NNNN_<id>/frames.jsonl` | Index of captured rolling and snapshot frames |
| `ring/` | Bounded rolling buffer of recent `.ppm` frames |
| `snapshots/` | Event, bookmark, pause, finish, and IPC snapshot frames |
| `commands/` | File IPC `req_<id>.json` / `ack_<id>.json` |
| `evidence/FB-NNNN/` | Frozen PNG frames and `window.json` pinned to each feedback item |
| `feedback.jsonl` | Append-only ledger (`create`, `update`, `delete`) |
| `track_reviews.json` | Per-track ratings (`status`, `fun`, `visuals`, `difficulty`, `verdict`, `summary`) |
| `REVIEW_REPORT.md`, `BACKLOG.md`, `backlog.json` | Generated reports and engineering backlog |

## Environment variables & CLI flags

- `--review-dir DIR` on `mini-car-racing` and `mcr_race_viewer` (or `MCR_REVIEW_DIR`).
- `MCR_REVIEW_FRAME_MS` (default `1000`): rolling frame capture interval.
- `MCR_REVIEW_RING_SIZE` (default `60`): max retained rolling frames.
- `MCR_REVIEW_TELEMETRY_STRIDE` (default `6`): telemetry tick stride (6 = 20 Hz).
- `mcr_race_viewer` replay flags: `--review-inputs PATH`, `--review-start-tick N`,
  `--review-stop-ticks N`, `--track-id ID`, `--laps N`.

## Quick start

```sh
# 1. Start a session and launch Enhanced
python3 analysis/scripts/mcr_track_review.py init --name pr57-round1
python3 analysis/scripts/mcr_track_review.py launch --resolution 1280x720

# Or jump directly into a single track
python3 analysis/scripts/mcr_track_review.py launch-track saltwind --model 4

# 2. Live status & voice-mode notes (normally invoked by Antigravity)
python3 analysis/scripts/mcr_track_review.py live --json
python3 analysis/scripts/mcr_track_review.py note "Tranco forte na aterrissagem" \
  --category jump --severity high --anchor auto --snapshot --json
python3 analysis/scripts/mcr_track_review.py rate saltwind \
  --status reviewed --fun 4 --visuals 5 --difficulty 2

# 3. Export backlog & verify fixes after rebuilding a track
python3 analysis/scripts/mcr_track_review.py export-backlog
python3 analysis/scripts/mcr_track_review.py replay FB-0001 --json
python3 analysis/scripts/mcr_track_review.py verify-fix FB-0001 \
  --course-file build/release/assets/experimental-league/0.1.0/saltwind.course --json
```

A replay repeats the recorded input tick by tick. On the recorded course it gives the recorded race again.
On a course whose road has moved nobody steers back, so the car soon drifts off, and anomalies after that say
nothing about the fix. It also has no detector for a car that is drawn on top of a bridge. For such changes use
`mcr_track_studio overpasses` and [league_drive_metrics.py](QA-HARNESS.md#experimental-league) as well.

See also the workspace skill [live-track-review](../.agents/skills/live-track-review/SKILL.md)
and the league guide [EXPERIMENTAL-LEAGUE.md](EXPERIMENTAL-LEAGUE.md).
