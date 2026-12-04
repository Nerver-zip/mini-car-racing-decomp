---
title: "MCR-12 natural Keep pickup and scoring"
summary: "Three target-guided, state-unmodified one-player world-41 Keep runs record pickup and up to three periodic points; native sample tests repeat the cadence."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - keep-the-flag
  - runtime
---

# MCR-12: Natural Keep pickup and repeated periodic scoring

- Investigation date: 2026-12-03.
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim SHA-256: `dec5e29e8e377d2fe0a6ae81e66d991d8a05dc829b2569b56836e1eec4d3b36e`.
- Relevant RVAs: `FUN_004201b0` (`0x201b0`), contact path
  `FUN_0040cf60` (`0xcf60`) through `FUN_0040f900` (`0xf900`) and
  `FUN_0040fcd0` (`0xfcd0`).
- Classification: three target-guided, one-player world-41 Keep runs observe
  the pickup point and up to three periodic awards; native sample replay agrees
  at the pickup boundary and repeated cadence. Other worlds and loss/finish
  cases remain unverified.

## Question

Do one-human original Keep sessions naturally award the pickup point and
repeated periodic points on the statically inferred carrier cadence?

## Original runtime observations

Run `20261203T233211Z-2383912` used the isolated headless runner, passed its
display-isolation smoke test, and entered Keep the Flag (variant 2) on world
41 with one participant and a one-minute time limit. The initial objective
was `(1.875, -7.03125, 0)`. The target-aware QA controller read the objective
from the instrumentation and sent only keyboard steering/throttle. It did not
write car pose, objective, carrier, score, timer, or other game state. A
synthetic one-driver profile fixture was used and the user's profile was
restored byte-for-byte. This is a naturally reached interaction through the
original vehicle and contact path, not unaided human play or a prepared state.

The trace has 1,075 post-update rows, coordinator ticks 0–1,074. Its contact
and scoring samples were:

| Coordinator tick | Carrier | Score | `+0x41458` | Observation |
| ---: | ---: | ---: | ---: | --- |
| 828 | -1 | 0 | — | Objective remains on the ground; no pickup. |
| 829 | 0 | 1 | 239 | Contact picks up the flag and immediately awards one point. |
| 1068 | 0 | 1 | 0 | Counter reaches zero without another point. |
| 1069 | 0 | 2 | 240 | Counter becomes negative, a point is awarded, and the counter resets. |
| 1074 | 0 | 2 | 235 | The carrier and second point remain present at the bounded stop. |

The score changes are 240 coordinator ticks apart, or 241 recorded rows
counting both endpoints. The trace ends before a second periodic award, carrier
loss, or match completion. It confirms the immediate pickup point and one
periodic increment for this one-player case.

Run `20261204T004745Z-2489698` entered variant-2 Keep on world 41 with one
participant and the initial objective at `(5.15625, -6.09375, 0)`. A bounded
controller planned waypoints over the decoded world-41 course mesh and sent
only keyboard steering/throttle input. It did not write vehicle pose, objective,
carrier, score, timer, or other game state. The user's profile fixture was
restored byte-for-byte. This is target-guided original driving evidence, not
unaided play or a full vehicle-physics comparison.

The trace has 1,537 post-update rows, coordinator ticks 0–1,536. It records a
pickup followed by two periodic awards in the same natural run:

| Coordinator tick | Carrier | Score | `+0x41458` | Observation |
| ---: | ---: | ---: | ---: | --- |
| 1,049 | -1 | 0 | 1 | Last sampled tick before pickup. |
| 1,050 | 0 | 1 | 239 | Contact picks up the flag and immediately awards one point. |
| 1,289 | 0 | 1 | 0 | First periodic counter reaches zero; score is unchanged. |
| 1,290 | 0 | 2 | 240 | First periodic point is awarded and the counter resets. |
| 1,530 | 0 | 2 | 0 | The repeated counter reaches zero; score is unchanged. |
| 1,531 | 0 | 3 | 240 | Second periodic point is awarded and the counter resets. |
| 1,536 | 0 | 3 | 235 | Carrier and score remain present at the bounded stop. |

The first periodic award follows pickup by 240 coordinator ticks. The second
follows the first by 241 ticks, matching the original counter's reset to 240,
decrement through zero, and award when it becomes negative. The trace ends five
updates after the second award; it does not reach carrier loss or match
completion.

Run `20261204T011221Z-2528022` entered variant-2 Keep on world 41 with one
participant, time limit 7,200 ticks, score limit 0, and initial objective
`(-0.46875, 2.8125, 0)`. The target began 7.94 units from the car; a bounded
controller followed a 48.184-unit route over the decoded world-41 course mesh
and sent only keyboard steering/throttle. It did not write vehicle pose,
objective, carrier, score, timer, or other game state. The profile fixture was
restored byte-for-byte. This remains target-guided original driving evidence,
not unaided play or a full vehicle-physics comparison.

The trace has 1,974 post-update rows, coordinator ticks 0–1,973. It records
three periodic awards after the pickup:

| Coordinator tick | Carrier | Score | `+0x41458` | Observation |
| ---: | ---: | ---: | ---: | --- |
| 1,235 | 0 | 1 | 239 | Contact picks up the flag and immediately awards one point. |
| 1,474 | 0 | 1 | 0 | First periodic counter reaches zero; score is unchanged. |
| 1,475 | 0 | 2 | 240 | First periodic point is awarded and the counter resets. |
| 1,715 | 0 | 2 | 0 | Second periodic counter reaches zero; score is unchanged. |
| 1,716 | 0 | 3 | 240 | Second periodic point is awarded and the counter resets. |
| 1,956 | 0 | 3 | 0 | Third periodic counter reaches zero; score is unchanged. |
| 1,957 | 0 | 4 | 240 | Third periodic point is awarded and the counter resets. |
| 1,973 | 0 | 4 | 224 | Carrier and score remain present; 5,585 match ticks remain. |

The pickup-to-first-award interval is 240 coordinator ticks; the next two
intervals are each 241 ticks. The observed run ends before carrier loss,
score-limit completion (the configured score limit is zero), or match expiry.

## Static REA evidence

Static analysis of the same pinned executable, recorded in
`analysis/evidence/FUN-MODE-RULE-STATIC.md`, shows the Keep path in
`FUN_004201b0`: a new carrier receives event 3 and counter 240 at
`0x4207f6..0x420820`; the counter decrements while a carrier exists and event
3 is emitted/reset when it becomes negative at `0x42091b..0x420983`. The
event-3 score increment is at `0x40ec80..0x40ec89`. All three natural traces
match the predicted first decrement, zero sample and negative-counter award.
The second and third traces observe repeated counter resets and awards. Static
instructions show a pathway; the traces supply runtime evidence for these
bounded one-player cases.

## Native comparison

`tests/fun_flag_world_test.cpp` now replays the original tick-828/829 contact
boundary through `FunFlagWorld` and `original_object_contact()`, using the
captured initial objective and vehicle geometry. Native contact rejects tick
828 and acquires at tick 829, producing score 1 and carrier 0. The test then
holds that sampled carrier pose and advances the session: score stays 1 at the
first zero-counter boundary, becomes 2 on the next update, stays 2 at the
second zero-counter boundary, becomes 3 on the next update, stays 3 at the
third zero-counter boundary, and becomes 4 on the next update. This matches
the three observed periodic intervals without pretending to replay
intervening vehicle movement.

The native update count starts at pickup and is therefore a relative counter,
not the race's absolute tick. The test does not compare RNG, candidate-list
construction, periodic points after the third observed award, or finish
guards. A separate [prepared carrier-loss trace](MCR-12-FUN-KEEP-CARRIER-LOSS.md)
observes one destruction/replacement sequence; these natural runs did not reach
carrier loss.

## Remaining gaps

- All three runs are target-guided one-player sessions on world 41; no other
  world or uncontrolled route is covered.
- Periodic points after the third observed award, natural carrier
  destruction/respawn, finish guards, pause, and score-limit completion need
  original traces. The prepared loss case is documented separately.
- Initial placement across launches and tracks still needs a controlled seed
  and shared-RNG comparison.
- The native test replays sampled contact and score timing, not a full
  vehicle-physics trajectory.
- No original game imagery is used or published for this result. Repetitive
  periodic PPM frame dumps were removed after trace verification; the state,
  telemetry and configuration traces remain under ignored local paths.

## Reproduction and retained artifacts

The first target-aware controller and config are under
`analysis/raw/qa-harness/fun-natural-keep-20261203/`; the later runs' bounded
mesh-route controller is under
`analysis/raw/qa-harness/fun-natural-keep-second-period-20261203/`. Both require
canonical local assets. The mesh-route controller uses a randomized objective, so
repeating the command creates a new runtime run rather than reproducing the
recorded tick values. Commands:

```sh
python3 analysis/raw/qa-harness/fun-natural-keep-20261203/drive_to_keep.py
cmake --build --preset dev --target mcr_fun_flag_world_tests mcr_fun_mode_session_tests
./build/dev/mcr_fun_flag_world_tests
./build/dev/mcr_fun_mode_session_tests
```

The third guided run, which targeted score 4, used:

```sh
python3 analysis/raw/qa-harness/fun-natural-keep-second-period-20261203/drive_to_keep.py
```

The original trace directory is
`analysis/raw/qa-harness/fun-natural-keep-20261203/interactive-keep-session/qa-io/`:

- Config SHA-256: `55a1ae1ebf8a58515202ed79cd8adb579d7614e6c14df20f272f2befc594e926`.
- `fun_state.bin`, 98,900 bytes, SHA-256
  `10ee8a2a8908886e1c429dcee996f84dc8c56ee51a855e96008e0f1de3fe0051`.
- `telemetry.bin`, 550,400 bytes, SHA-256
  `9c8000f5497c35380c2c890a72d73328299f7b19de4682bd8d3322d5e124ffae`.
- `fun_launch_car.bin`, 1,312 bytes, SHA-256
  `043c20267bb0abc7d14ca94b55a8e93a54fdda61cf4d2b89358ba68a1ababd0d`.

The second run's retained `fun_state.bin` is 141,404 bytes, SHA-256
`b8541ab7dae6e82a6ee2c09fbb151023e383ef41a6638077a617d451589b4bf7`; its
`telemetry.bin` is 786,944 bytes, SHA-256
`1de631789f3cb8b60c88677f58c1306526faa2b7fd5bf67713c1ba20b496fa6c`. The
config SHA-256 is `55a1ae1ebf8a58515202ed79cd8adb579d7614e6c14df20f272f2befc594e926`.
Traces remain under
`analysis/raw/qa-harness/fun-natural-keep-second-period-20261203/natural-double-period-success/qa-io/`.
The third run's retained `fun_state.bin` is 181,608 bytes, SHA-256
`c1795908e12f8f2eda3114726ccf16fffd7c59f3cd76d8d75d63ba2bfa234d25`; its
`telemetry.bin` is 1,010,688 bytes, SHA-256
`5a79d58d08e269952ce3c31644c4d24203e5d551fc17e14f151fb058efc8104f`. Its
traces remain under
`analysis/raw/qa-harness/fun-natural-keep-second-period-20261203/natural-triple-period-success/qa-io/`.
The installed profile before and after both runs hashes to
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`. The
runner confirmed matching repository/mounted executable and DAT hashes and
exited cleanly. Repetitive PPM frame dumps were removed after trace verification;
no original game imagery is used or published.
