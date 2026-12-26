---
name: live-track-review
description: >-
  Run a live Experimental League track review session while the user drives
  and talks in Antigravity Voice Mode: monitor live telemetry, pin spoken
  feedback to exact track spots/anomalies, freeze PNG evidence, rate tracks,
  export prioritized backlogs, and verify fixes via deterministic replay.
---

# Live Track Review (Voice Mode Playbook)

Use this skill whenever the user drives the Experimental League (PR #57) tracks
while giving spoken feedback in **Antigravity Voice Mode**.

## Operating Rules

- **Keep voice replies ultra-concise (1–2 sentences)** while the user is driving.
  Confirm what you logged and where (`FB-XXXX` + track + spot/anomaly). Never
  read long JSON dumps aloud.
- **No custom microphone capture.** The user speaks through Antigravity Voice
  Mode; the game only records read-only driving telemetry, anomalies, lossless
  input transitions, and rolling screenshots.
- **Correlate immediately.** Every time the user mentions an issue, impression,
  jump, wall hit, occlusion, surface feel, or praise, run `note` right away so
  the voice-latency window catches the right tick and freezes the PNGs.

## Session Flow

1. **Start or check session:**
   ```sh
   python3 analysis/scripts/mcr_track_review.py init --name "pr57-round1"
   python3 analysis/scripts/mcr_track_review.py launch --resolution 1280x720
   # Or jump straight to a single track:
   python3 analysis/scripts/mcr_track_review.py launch-track saltwind --model 4
   ```
   (User can also press **`F9`** in-game to drop a manual bookmark + snapshot.)

2. **Check live state when answering "where am I / what just happened?":**
   ```sh
   python3 analysis/scripts/mcr_track_review.py live --json
   ```

3. **Log every spoken comment immediately:**
   ```sh
   python3 analysis/scripts/mcr_track_review.py note "<resumo fiel da fala>" \
     --category jump --severity high --anchor auto --snapshot --json
   ```
   Categories: `physics`, `collision`, `jump`, `visibility`, `surface`, `visual`,
   `layout`, `difficulty`, `checkpoint`, `seam`, `audio`, `ui`, `fun`, `idea`,
   `praise`, `general`.
   Severities: `blocker`, `high`, `medium`, `low`, `praise`, `idea`.
   Anchor modes: `auto` (default: F9 bookmark -> PT/EN keyword anomaly match ->
   pause tick -> post-race -> 3 s voice delay), `now`, `last-event`,
   `last-bookmark`, `seconds-ago:N`, `tick:T`.

4. **Rate each track when the user finishes it:**
   ```sh
   python3 analysis/scripts/mcr_track_review.py rate <track> \
     --status needs-fix --fun 4 --visuals 5 --difficulty 3 \
     --summary "<resumo>" --json
   ```

5. **Curate notes if the user corrects something:**
   ```sh
   python3 analysis/scripts/mcr_track_review.py update FB-0003 --severity blocker
   python3 analysis/scripts/mcr_track_review.py delete FB-0004
   ```

6. **Track progress & compile the engineering backlog:**
   ```sh
   python3 analysis/scripts/mcr_track_review.py progress
   python3 analysis/scripts/mcr_track_review.py export-backlog
   ```

7. **Verify a fix later against the original recorded drive:**
   ```sh
   python3 analysis/scripts/mcr_track_review.py verify-fix FB-0003 --course-file path/to/new.course --json
   ```

Full architecture and formats: [LIVE-TRACK-REVIEW.md](../../../docs/LIVE-TRACK-REVIEW.md).
