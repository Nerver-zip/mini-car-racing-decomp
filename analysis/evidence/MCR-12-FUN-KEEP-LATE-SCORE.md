---
title: "MCR-12 prepared Keep periodic award from score 14"
summary: "A bounded original world-41 run observes one periodic Keep award from a prepared score-14 baseline; the native regression now exercises fourteen scoring intervals."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - keep-the-flag
  - runtime
---

# MCR-12: Prepared Keep periodic award from score 14

- Investigation date: 2026-12-04.
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim SHA-256: `fc01a5c77c29d56977928566c2363341922ce65e058786274878b5e3b481151c`.
- Relevant function: `FUN_004201b0`, RVA `0x201b0` in the pinned executable.
  The existing static note records Keep pickup setup at `0x4207f6..0x420820`
  and periodic scoring at `0x42091b..0x420983`.

## Original runtime observation

Isolated run `20261204T080038Z-2974278` entered Keep (variant 2) on world 41
with one participant, score limit 0 and configured time 7,200 updates. It used
the existing `FUN_PREPARE_PICKUP=1` probe, which moves car 0 onto the generated
objective immediately before an original update. The original contact path
then assigned carrier 0, awarded the pickup point, and set the counter to 239.

The new research-only `FUN_PREPARE_KEEP_SCORE=14` hook ran after that original
update. Its guard required variant 2, carrier 0, score 1 and counter 239; it
then wrote only the vehicle score field `+0xaf4`. It did not write the carrier,
counter, objective, health, active flag, timer, or finish state. The shim log
records that the guard matched. The score of 14 is therefore a prepared
baseline, not fourteen points earned in this run. The pickup position was also
prepared; this was not naturally driven gameplay.

With neutral input for the bounded run, the original coordinator produced:

| Coordinator tick | Carrier | Counter `+0x41458` | Score | Health / active | Remaining time | Observation |
| ---: | ---: | ---: | ---: | --- | ---: | --- |
| 500 | 0 | 239 | 14 | 60 / 1 | 7,058 | Original pickup completed; shim then prepared score 14. |
| 739 | 0 | 0 | 14 | 60 / 1 | 6,819 | Counter reached zero; no point yet. |
| 740 | 0 | 240 | 15 | 60 / 1 | 6,818 | Original periodic path awarded one point and reset the counter. |
| 800 | 0 | 180 | 15 | 60 / 1 | 6,758 | Carrier remained active; no finish transition. |

This verifies one original periodic award while the score baseline is 14. It
does not verify an uninterrupted natural fourteenth periodic award after
thirteen naturally earned periodic points, nor a score-limit finish guard.
The five target-guided natural runs still establish at most thirteen periodic
awards; see [natural Keep evidence](MCR-12-FUN-NATURAL-KEEP.md).

## Native comparison

`tests/fun/fun_flag_world_test.cpp` starts from the sampled natural world-41 Keep
pickup, holds the carrier pose, and checks fourteen periodic intervals. The
native sequence reaches score 15 at relative update 3,374; its fourteenth
interval is bounded by this original prepared-score sample. This exercises the
native scoring rule beyond the previous thirteen-interval regression, but does
not replay the original vehicle trajectory or earn the prepared original
baseline through earlier periods.

The original instruction paths are documented in
`analysis/evidence/FUN-MODE-RULE-STATIC.md` against the executable hash above.
No new REA/Ghidra session was needed for this run; the runtime probe uses those
existing offsets and labels the score preparation explicitly.

## Provenance, reproducibility and limits

The retained, Git-ignored probe and traces are under
`analysis/raw/qa-harness/fun-keep-late-score-20261204/`:

- `qa-io/fun_lifecycle.bin`: 801 rows / 60,876 bytes, SHA-256
  `13474975ef1b95f30c4a55098ad5238d4aa06e72d577c93bbd0bff7d9fc3b970`.
- `qa-io/fun_state.bin`: 801 rows / 73,692 bytes, SHA-256
  `53e958f8cb549ae8d080e23dcfa157ca17e773c21322a22424f72e835d047118`.
- `interactive-config.txt`: SHA-256
  `dd9922c044f10d6fb1a6892194f8e2a13c974b59b1909df87821143d449fbe3a`.
- Synthetic profile fixture: SHA-256
  `17f794f9752f355c955e28941685acc766ac6734e66a40936f684e8d4e5cd82c`.
- Installed profile before and after: SHA-256
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
- The isolated Xvfb smoke passed, the entrypoint exited 0, and the mounted
  executable/DAT hashes matched before and after. No host display was used.

Reproduce with canonical local assets:

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/raw/qa-harness/fun-keep-late-score-20261204/probe_keep_late_score.py
cmake --build --preset dev --target mcr_fun_flag_world_tests
./build/dev/mcr_fun_flag_world_tests
```

The run verifies one mode, track, participant and prepared score. Other tracks,
natural score growth beyond thirteen periodic awards, score-limit behavior,
other carrier-loss causes and full movement parity remain open.

## Score-limit finish while carrying (2026-12-07)

Run `20261207T033148Z-2498412` (shim DLL `45135e61...`, world 41, Keep, one
driver, profile restored to `f3e2723d...`, smoke passed) selected **Score** on
the Fun options screen after Keep, then pressed Ok. The options capture at 79
seconds shows the Score button selected and the value field reading `1` with the
label **Points**. The original coordinator's score-limit field (`+0x41438`, the
`limit` column) read **10** at tick 0, so the displayed `1` and the stored limit
disagree. The mapping is established in the options section below.

With `FUN_PREPARE_PICKUP=1` at tick 500 (no approach step needed for Keep), the
original recorded carrier 0 and score 1 at tick 500 with counter 239. Periodic
awards followed at 740, 981, ..., 2668 (score 10). At tick 2668 the counter
reset to 240 and score reached the limit. The finished count became 1 at tick
2669 with finish timer 599 and remaining 0, since Score mode does not run the
time counter. Carrier stayed 0 through tick 3267. The counter froze at 240 from
tick 2668 onward, and no award followed. This is an observed Keep score-limit
finish while carrying. It is state-prepared only at the pickup, and no Keep
results screen was captured.

Native source check, read-only: `FunModeSession::tick` (`src/simulation/fun_mode_session.cpp`
lines 25-30) stops updating the carrier after `finished()`, which matches the
frozen counter. The native score-limit comparison was not run.

## Options slider to displayed text to stored limit (2026-12-07)

Question: what does the Fun options slider display, and what limit does the
coordinator store, for Keep, Deathmatch and Capture the Flag?

- Binary: executable SHA-256 `75df2508...`, DAT `0ee5d9ef...`, ISO `13eec494...`,
  QA shim DLL `2954d8bd...`. Isolated smoke passed before each launch; the runner
  default headless mode was used.
- Method: batch mode (`FUN_TRACE=1`, 30 simulated ticks, no `FUN_PREPARE_*`
  option). The click route selects the mode radio (x=320; Deathmatch y=96,
  Capture y=126, Keep y=156), clicks the limit slider at `(x, 212)`, selects Score,
  shows the options screen (screenshot at 79 s), then presses Ok and confirms the
  track. The stored limit is `fun_state.bin` word 6 at race entry (tick 0). Profile:
  the synthetic one-driver fixture, restored by hash (`f3e2723d...`).
- Scripts (ignored local): `analysis/raw/qa-harness/<run>/` with the runner
  wrapper in `/home/nerver/.claude/jobs/c4271812/tmp/g1/run_options.sh`.

| Mode | Slider click x | Displayed (screenshot) | Stored limit (word 6) | Runner id |
| --- | ---: | --- | ---: | --- |
| Keep | 430 | `1` `Points` (viewed) | 10 | `20261207T093413Z-2915067` |
| Keep | 492 | `40` `Points` (viewed) | 400 | `20261207T093214Z-2912695` |
| Keep | 555 | `100` `Points` (viewed) | 1000 | `20261207T092152Z-2897484` |
| Deathmatch | 430 | not viewed | 1 | `20261207T092431Z-2903248` |
| Deathmatch | 555 | `100` `Points` (viewed) | 100 | `20261207T092625Z-2905909` |
| Capture the Flag | 430 | not viewed | 1 | `20261207T092819Z-2908070` |
| Capture the Flag | 555 | `100` `Points` (viewed) | 100 | `20261207T093012Z-2910314` |

The earlier Keep run `20261207T033148Z-2498412` (slider at 430) also read stored
10 with the `1 Points` text.

Observed: the slider value 1..100 is displayed unchanged with the label `Points`
(Score). The stored limit equals the value for Deathmatch and Capture the Flag and
ten times the value for Keep. The original `1 Points / 10` pair is therefore the
Keep ×10 rule, not a display error. The Keep value 40 read 400 and the value 100
read 1000, which rules out a different rule at the ends.

Native comparison (static code reading, no native run): `FunModeLimit`
(`src/simulation/fun_mode_limit.cpp` lines 12-14) sets `score_limit = value x 10`
for Keep and `value x 1` otherwise. The options screen shows the raw
`state.fun_limit` with the `Points` or `Minutes` label
(`src/app/frontend_compose.cpp` lines 482-485), and the race session is built from
the same value (`src/app/native_frontend.cpp` around line 2692). All observed
points agree. No native/original discrepancy was found for the score limit.

Not verified: the Deathmatch and Capture displays at 430 (state read only); the
Keep HUD denominator during a race (D-22 stays Open for that reason); the Minutes
mapping beyond value 1 (one earlier run stored configured time 7200 at Minutes
value 1, matching the native `value x 7200`); and Money, which was not varied.
The Capture the Flag runs in the MCR-12 driven notes clicked Minutes, not Score,
so their stored limit was the 7200-tick time limit, not a score limit.
