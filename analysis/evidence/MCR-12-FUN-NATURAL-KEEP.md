---
title: "MCR-12 natural Keep pickup and scoring"
summary: "A target-guided, state-unmodified one-player world-41 Keep run records objective pickup and the first periodic point; native samples reproduce contact and cadence."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - keep-the-flag
  - runtime
---

# MCR-12: Natural Keep the Flag pickup and scoring

- Investigation date: 2026-12-03.
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim SHA-256: `dec5e29e8e377d2fe0a6ae81e66d991d8a05dc829b2569b56836e1eec4d3b36e`.
- Relevant RVAs: `FUN_004201b0` (`0x201b0`), contact path
  `FUN_0040cf60` (`0xcf60`) through `FUN_0040f900` (`0xf900`) and
  `FUN_0040fcd0` (`0xfcd0`).
- Classification: observed one target-guided, one-player world-41 Keep pickup,
  immediate point and first periodic point; native sample replay agrees at
  the pickup boundary and cadence. Other worlds and loss/finish cases remain
  unverified.

## Question

Does a one-human original Keep session naturally award the pickup point and
the next point on the statically inferred carrier cadence?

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

## Static REA evidence

Static analysis of the same pinned executable, recorded in
`analysis/evidence/FUN-MODE-RULE-STATIC.md`, shows the Keep path in
`FUN_004201b0`: a new carrier receives event 3 and counter 240 at
`0x4207f6..0x420820`; the counter decrements while a carrier exists and event
3 is emitted/reset when it becomes negative at `0x42091b..0x420983`. The
event-3 score increment is at `0x40ec80..0x40ec89`. The natural trace matches
the predicted first decrement, zero sample and negative-counter award. Static
instructions show a pathway; the trace supplies runtime evidence for this
bounded case.

## Native comparison

`tests/fun_flag_world_test.cpp` now replays the original tick-828/829 contact
boundary through `FunFlagWorld` and `original_object_contact()`, using the
captured initial objective and vehicle geometry. Native contact rejects tick
828 and acquires at tick 829, producing score 1 and carrier 0. The test then
holds that sampled carrier pose and runs the actual session update for the
captured cadence: score stays 1 at the zero-counter boundary and becomes 2 on
the next update. It verifies pickup and score timing without pretending to
replay the intervening vehicle movement.

The native update count starts at pickup and is therefore a relative counter,
not the race's absolute tick. The test does not compare RNG, candidate-list
construction, later periodic points, carrier loss, or finish guards.

## Remaining gaps

- Only one guided one-player run on world 41 is covered.
- Later periodic points, carrier destruction/loss, inactive-carrier handling,
  finish guards, pause, and score-limit completion need original traces.
- Initial placement across launches and tracks still needs a controlled seed
  and shared-RNG comparison.
- The native test replays sampled contact and score timing, not a full
  vehicle-physics trajectory.
- No original game imagery is used or published for this result. Repetitive
  periodic PPM frame dumps were removed after trace verification; the state,
  telemetry and configuration traces remain under ignored local paths.

## Reproduction and retained artifacts

The target-aware controller and config are under
`analysis/raw/qa-harness/fun-natural-keep-20261203/`. Run with canonical local
assets using:

```sh
python3 analysis/raw/qa-harness/fun-natural-keep-20261203/drive_to_keep.py
cmake --build --preset dev --target mcr_fun_flag_world_tests mcr_fun_mode_session_tests
./build/dev/mcr_fun_flag_world_tests
./build/dev/mcr_fun_mode_session_tests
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

The installed profile before and after the run hashes to
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`. The
runner confirmed matching repository/mounted executable and DAT hashes and
exited cleanly.
