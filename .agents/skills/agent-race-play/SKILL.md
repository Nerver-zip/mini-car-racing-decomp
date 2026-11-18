---
name: agent-race-play
description: >-
  Interactively drive Asphalt Duell inside an isolated headless Wine session at
  120 Hz, inspect state and pre-HUD screenshots between chunks, compare against
  mcr_race_viewer, and cleanly restore the prefix.
---

# Agent Interactive Race Play

Use `mcr_qa_harness.py play` when exploring specific track features, corners,
ramps, collisions, or shadow bugs iteratively without guessing open-loop timers.

## Session Lifecycle

1. **Start** (navigates menus once and pauses at first unfrozen driving tick
   with initial pre-HUD frame captured):

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py play start \
     --session-dir analysis/raw/qa-harness/play-session \
     --course 0 --model 2 --iso /mnt/asphalt
   ```

2. **Observe** the initial frame (`<session_dir>/frame_000000.png` or printed
   `frame_png` path) with `read_file` and check `state` JSON.

3. **Step forward** in crisp `N`-tick chunks (`6` ticks = 1 input poll frame;
   `60` ticks = 0.5s; keys comma-separated from `up,down,left,right,space,r`).
   Add `--compare-native` whenever you want an instant `diff_report.md` and
   triptych up to the current tick:

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py play step \
     --session-dir analysis/raw/qa-harness/play-session \
     --ticks 60 --keys up,left --compare-native
   ```

4. **Check status** at any time:

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py play status \
     --session-dir analysis/raw/qa-harness/play-session
   ```

5. **Always stop cleanly** when finished so `run-mcr03-wine.sh` restores
   `syswow64/dinput.dll` and removes `drive_c/qa-io`:

   ```sh
   python3 analysis/scripts/mcr_qa_harness.py play stop \
     --session-dir analysis/raw/qa-harness/play-session
   ```

## Notes for Reasoning About Observations

- Because virtual time stops while the shim waits in `poll_interactive_commands()`,
  long thinking pauses between `play step` calls never cause catch-up drops.
- Prefer step sizes that are multiples of `6` (`6, 12, 30, 60`) to align with
  the original `6`-tick (`20 Hz`) `FUN_00447f50` input polling boundary.
- Steering convention difference to watch for: in Native `VehicleInput`,
  `steering = +1.0` turns left (`-1.0` turns right), whereas original driver byte
  `+0x10` uses `-100` for left and `+100` for right (already mapped cleanly in
  [telemetry.py](../../../analysis/qa_harness/telemetry.py)).
- Full harness design: [QA-HARNESS.md](../../../docs/QA-HARNESS.md).
