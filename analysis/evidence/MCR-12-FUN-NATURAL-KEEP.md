---
title: "MCR-12 natural Keep pickup, scoring, carrier loss and respawn"
summary: "Five instrumented, target-guided one-player world-41 Keep runs record pickup, up to thirteen natural periodic awards, and a natural carrier loss and respawn; a separate prepared-score trace observes one later periodic award."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - keep-the-flag
  - runtime
---

# MCR-12: Natural Keep pickup, repeated scoring, carrier loss and respawn

- Investigation dates: 2026-12-03 and 2026-12-04.
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim SHA-256 for the first three natural runs:
  `dec5e29e8e377d2fe0a6ae81e66d991d8a05dc829b2569b56836e1eec4d3b36e`.
- Relevant RVAs: `FUN_004201b0` (`0x201b0`), contact path
  `FUN_0040cf60` (`0xcf60`) through `FUN_0040f900` (`0xf900`) and
  `FUN_0040fcd0` (`0xfcd0`).
- Classification: five target-guided, one-player world-41 Keep runs observe
  pickup and up to thirteen periodic awards. The fifth also observes natural
  barrier-induced destruction, next-update carrier clear/objective replacement,
  and a 120-update respawn. Native sampled tests cover pickup, thirteen score
  cycles and score preservation on carrier loss. Other worlds, finish guards,
  and a full driving-trajectory comparison remain unverified.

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

Run `20261204T024632Z-2633425` entered variant-2 Keep on world 41 with one
participant, a 7,200-tick time limit, score limit 0, and initial objective
`(-1.875, 0.46875, 0)`. A bounded route controller read the objective and
vehicle telemetry and sent only steering/throttle input. It did not write car
pose, objective, carrier, score, health, timer, or other game state. The run
used the read-only lifecycle trace hook and virtual clock; it is an instrumented
target-guided interaction, not unaided play or a full vehicle-physics
comparison. The synthetic profile fixture was restored byte-for-byte.

The trace has 1,875 post-update rows, coordinator ticks 0–1,874. It records a
natural pickup and four periodic awards in one run:

| Coordinator tick | Carrier | Score | `+0x41458` | Remaining time | Observation |
| ---: | ---: | ---: | ---: | ---: | --- |
| 901 | -1 | 0 | 1 | 6,657 | Last sampled update before contact. |
| 902 | 0 | 1 | 239 | 6,656 | Natural contact picks up the flag and awards one point. |
| 1,141 | 0 | 1 | 0 | 6,417 | First periodic counter reaches zero; score is unchanged. |
| 1,142 | 0 | 2 | 240 | 6,416 | First periodic point; counter resets. |
| 1,382 | 0 | 2 | 0 | 6,176 | Second periodic counter reaches zero. |
| 1,383 | 0 | 3 | 240 | 6,175 | Second periodic point; counter resets. |
| 1,623 | 0 | 3 | 0 | 5,935 | Third periodic counter reaches zero. |
| 1,624 | 0 | 4 | 240 | 5,934 | Third periodic point; counter resets. |
| 1,864 | 0 | 4 | 0 | 5,694 | Fourth periodic counter reaches zero. |
| 1,865 | 0 | 5 | 240 | 5,693 | Fourth periodic point; counter resets. |
| 1,874 | 0 | 5 | 231 | 5,684 | Carrier remains active after the bounded stop. |

The first periodic award follows pickup by 240 coordinator updates. Each of
the next three awards follows its predecessor by 241 updates. Health remains
60 and the vehicle remains active through the stop. The configured score limit
is zero, so this run does not exercise score-limit completion, carrier loss,
respawn, or match expiry.

Run `20261204T033223Z-2684979` entered variant-2 Keep on world 41 with one
participant, a 7,200-tick time limit, score limit 0, and initial objective
`(0.46875, 5.15625, 0)`. A target-guided controller read objective and vehicle
telemetry and sent keyboard steering/throttle only. It wrote no vehicle pose,
objective, carrier, score, health, or timer state. The synthetic profile
fixture was restored byte-for-byte. The controller repeatedly drove toward
course boundaries; the original collision and vehicle lifecycle paths applied
the damage. This was instrumented and virtual-clocked target-guided driving,
not unaided human play or a full physics comparison.

The post-update lifecycle trace has 4,505 rows, coordinator ticks 0–4,504. It
records the immediate pickup point plus thirteen periodic awards before the
vehicle is destroyed:

| Coordinator tick | Carrier | Score | `+0x41458` | Observation |
| ---: | ---: | ---: | ---: | --- |
| 1,001 | -1 | 0 | 1 | Last sampled update before pickup. |
| 1,002 | 0 | 1 | 239 | Natural contact assigns the carrier and awards the pickup point. |
| 1,241 | 0 | 1 | 0 | First periodic counter reaches zero. |
| 1,242 | 0 | 2 | 240 | First periodic award. |
| 1,483 | 0 | 3 | 240 | Second periodic award. |
| 1,724 | 0 | 4 | 240 | Third periodic award. |
| 1,965 | 0 | 5 | 240 | Fourth periodic award. |
| 2,206 | 0 | 6 | 240 | Fifth periodic award. |
| 2,447 | 0 | 7 | 240 | Sixth periodic award. |
| 2,688 | 0 | 8 | 240 | Seventh periodic award. |
| 2,929 | 0 | 9 | 240 | Eighth periodic award. |
| 3,170 | 0 | 10 | 240 | Ninth periodic award. |
| 3,411 | 0 | 11 | 240 | Tenth periodic award. |
| 3,652 | 0 | 12 | 240 | Eleventh periodic award. |
| 3,893 | 0 | 13 | 240 | Twelfth periodic award. |
| 4,134 | 0 | 14 | 240 | Thirteenth periodic award. |

The first periodic award follows pickup by 240 updates; all twelve later
intervals are 241 updates. At tick 4,367 health first becomes negative (`3`
to `-5`), the active byte `+0x795` clears, score remains 14, and request byte
`+0x3b708` becomes 1 while carrier 0 is still recorded. At tick 4,368 the
coordinator clears the carrier to `-1`, clears the request byte, and replaces
the objective at `(0.46875, 2.34375, 0)`. Score remains 14 and 3,190 match
ticks remain. The original restores health to 60 and sets the active byte at
tick 4,487, exactly 120 updates after the first inactive tick. The objective
remains at the replacement position. No score-limit or time-expiry transition
occurs. Health changes again from `-5` to `-7` at tick 4,369 while inactive;
the cause of that additional change is not isolated.

The `+0x795` field is a byte. The lifecycle trace stores a dword beginning
there; the table above uses its least-significant byte only.

## World-44 natural Keep pickup and periodic awards (2026-12-07)

Question: does a wall-aware, state-unmodified controller reach a natural Keep
pickup on world 44, and does the original periodic scoring keep its cadence
after the pickup?

- Binary: executable SHA-256 `75df2508...`, DAT `0ee5d9ef...`, ISO `13eec494...`;
  QA shim DLL `2954d8bd...`; isolated smoke passed before each launch (run
  `20261207T092118Z-2896390`, then the game runs listed below).
- Controller: `analysis/qa_harness/fun_ctf_route_driver.py --mode keep --world 44`.
  It plans over the world-44 face graph to the flag, then sends neutral input once
  carrying. It writes no game state. The menu route selects Keep, the default Score
  limit and slider value 1 (stored limit 10). Profile: synthetic fixture, restored
  by hash.

| Run (runner id) | Start flag | Pickup update (counter, score) | Award updates (counter, score) | Gaps |
| --- | --- | --- | --- | --- |
| r1 `20261207T093637Z-2917993` | (5.15625, 7.03125, 0) | 1911 (239, 1), health 60 | 2151 (240, 2); 2392 (240, 3) | 240, 241 |
| r2 `20261207T094039Z-2924285` | (-5.15625, 7.96875, 0) | 1286 (239, 1), health 50 | 1526 (240, 2); 1767; 2008; 2249; 2490; 2731 (240, 7) | 240, then 241 x5 |

Values come from the per-update `fun_state.bin` rows (every update, contiguous
ticks), not from the driver's 6-tick samples, which placed the events a few ticks
late in the driver log.

Observed: the carrier and the pickup point (score 1) appear on the same update,
with the counter at 239. The counter reaches 0 on the update before each award
and is reset to 240 on the award update. The first award follows the pickup by
240 updates and each later award by 241, so periodic cadence after the first
award is 241 updates. Six periodic awards were observed in r2 (scores 2 to 7),
with no finish; the score limit was 10. Health was 60 in r1 and fell from 60 to
50 during the approach in r2 (a wall-contact event on the route); it stayed at
that value through the awards.

Native check (static code reading, not a native run): `FunModeScore::flag_acquired`
adds the pickup point and sets `keep_counter_` to 240, `carrier_update` decrements
and awards when the counter drops below zero and then resets it to 240
(`src/simulation/fun_mode_score.cpp` lines 30-56). With the original's counter of
239 at pickup, this predicts a first award 240 updates after pickup and 241
updates thereafter. The observed ticks agree. The ordering of the decrement on the
acquisition update is inferred from the counter value and is not checked by a
native test.

Limits: two world-44 runs, one carrier each, neutral after pickup; the score-limit
finish was not reached on this route. Flag placement differs by run, and no
RNG-trace comparison was made. This is not a comparison of the native vehicle
trajectory.

## Natural Keep pickup and periodic award on worlds 46 and 49 (2026-12-07)

Question: does the wall-aware controller reach a natural Keep pickup on two
further worlds of different size (46: 1,162 faces; 49: 236 faces), and does the
first periodic award keep the 240-update interval seen on world 44?

- Binary, DAT, ISO and shim as in the Score-limit CTF section of
  [MCR-12-FUN-NATURAL-PICKUP.md](MCR-12-FUN-NATURAL-PICKUP.md): executable
  `75df2508...`, shim `2954d8bd...`. The runner's isolated smoke passed before
  each launch; the profile was restored by hash after both runs.
- Controller: `fun_ctf_route_driver.py --mode keep --awards 2 --max-tick 4500`,
  unchanged. Start events read `score_limit 10` (slider value 1 times ten), so
  the limit was not reached. Placement check as in the CTF section (per-update
  `fun_state.bin` rows, native index from the recorded state).

| Run (runner id) | Start flag XYZ (RNG calls, count, face; index) | Pickup update (score, counter, health) | Periodic award (update, score, counter) | Interval |
| --- | --- | --- | --- | ---: |
| `mcr12-keep-w46-r1` `20261207T103516Z-2993834` | (-2.8125, 7.03125, 0) (85, 619, 2; 600), native match | 2686 (1, 239, 15) | 2926 (2, 240) | 240 |
| `mcr12-keep-w49-r1` `20261207T103844Z-2997452` | (2.34375, -6.09375, 0) (65, 349, 189; 48), native match | 654 (1, 239, 57) | 894 (2, 240) | 240 |

Observed: the pickup point and the carrier appear on the same update with the
counter at 239, as on world 44. The first periodic award comes 240 updates after
the pickup, and the counter is reset to 240 on that update. The RNG call counter
does not change between pickup and award in either run. This matches the native
counter rule cited in the world-44 section.

Limits: the driver's Keep stop rule counts the pickup point as the first award,
so `--awards 2` ended after one periodic award in each run. The second award
(interval 241 in world 44) is therefore not observed here. The runs are
one-carrier, neutral-after-pickup sessions. World 46 picked up the flag at health
15. No native trajectory or RNG-trace comparison was made.

## World-50 natural Keep pickup and periodic award (2026-12-07)

- Run `mcr12-keep-w50-r1`, runtime evidence `20261207T112828Z-3076810`: repository
  driver `fun_ctf_route_driver.py --mode keep --world 50 --awards 2 --max-tick 4500`,
  no lane hold (Keep holds the car neutral after pickup). Executable `75df2508...`,
  DAT `0ee5d9ef...`; isolated smoke passed; profile restored by hash; runner exit 0.
- Start flag (-2.8125, -3.75, 0), count 567, index 102 (native probe face and XYZ match).
  Pickup tick 1041 (score 1, counter 239, health 50). The first periodic award is at
  tick 1281 (score 2, counter 240): an interval of 240 updates, as on worlds 44, 46 and 49.
  The driver samples (1044 and 1284) lag the rows by up to six ticks, as in the
  Score-limit notes.
- Limit: the Keep stop rule counts the pickup as the first award, so `--awards 2`
  ends after one periodic award. The second periodic award is not observed.
- Placements: rows reconcile with the recorded RNG counter (one draw per placement
  and four-count draws without placement at tick 722, before the pickup). No
  native trajectory comparison.

## Static REA evidence

Static analysis of the same pinned executable, recorded in
`analysis/evidence/FUN-MODE-RULE-STATIC.md`, shows the Keep path in
`FUN_004201b0`: a new carrier receives event 3 and counter 240 at
`0x4207f6..0x420820`; the counter decrements while a carrier exists and event
3 is emitted/reset when it becomes negative at `0x42091b..0x420983`. The
event-3 score increment is at `0x40ec80..0x40ec89`. All five natural traces
match the predicted pickup and periodic counter behavior; the fifth observes
thirteen periodic awards and the carrier-loss request/clear sequence. Static
instructions show a pathway; the traces supply runtime evidence for these
bounded one-player cases. A separate prepared-score run observes the periodic
path award one point from a score-14 baseline; see
[late-score evidence](MCR-12-FUN-KEEP-LATE-SCORE.md). This is not a naturally
earned fourteenth periodic award.

## Native comparison

`tests/fun/fun_flag_world_test.cpp` replays the first run's original tick-828/829
contact boundary through `FunFlagWorld` and `original_object_contact()`, using
the captured initial objective and vehicle geometry. Native contact rejects
tick 828 and acquires at tick 829, producing score 1 and carrier 0. The test
then holds that sampled carrier pose and advances the session through fourteen
periodic cycles, checking every zero-counter sample and subsequent point. It
reaches score 15 at relative update 3,374; the final interval is bounded by the
separate original prepared-score sample. Setting the carrier inactive then
clears ownership, places an objective, and preserves score 15. This sampled
regression does not replay intervening vehicle movement or the original
120-update respawn trace.

The native update count starts at pickup and is therefore a relative counter,
not the race's absolute tick. The test does not compare RNG, candidate-list
construction, an uninterrupted natural award after the thirteenth periodic
point, or finish guards.
The [carrier-loss evidence](MCR-12-FUN-KEEP-CARRIER-LOSS.md) contains both the
prepared probe and the natural destruction/replacement/respawn trace.

## Remaining gaps

- The five runs above are target-guided one-player sessions on world 41. World
  44 is covered only by the two-run section below, with neutral input after pickup.
- An uninterrupted natural periodic award after the thirteenth, other natural
  loss causes, finish guards, pause, and score-limit completion still need
  original traces. The natural death route uses wall-targeted input and is not
  unaided. The prepared score-14 award is bounded by
  [its separate evidence note](MCR-12-FUN-KEEP-LATE-SCORE.md).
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

The fourth-award run used the target-guided keyboard controller:

```sh
python3 analysis/raw/qa-harness/fun-natural-keep-fourth-20261204/drive_to_keep_fourth.py
```

The fifth run, which continued through thirteen periodic awards and natural
carrier loss/respawn, used:

```sh
python3 analysis/raw/qa-harness/fun-natural-keep-death-20261204/drive_to_keep_death.py
```

This controller uses a fresh objective placement and does not reproduce the
recorded tick sequence on every invocation. The compact lifecycle and state
trace hashes, preparation status and runner results are listed in the
[carrier-loss evidence](MCR-12-FUN-KEEP-CARRIER-LOSS.md). Its PPM diagnostic
frames were removed after verification to preserve disk space.

Its trace directory is
`analysis/raw/qa-harness/fun-natural-keep-fourth-20261204/interactive-keep-fourth-run-2/qa-io/`:

- QA shim DLL SHA-256: `d0d876f2a030d952a28ef32a9cedc29d0ec57f70ad863e319c6261cf0da05083`.
- Config SHA-256: `4b70c245c36093b03ec14871f7cb7cd4215546c7a546f9ca2d44a0432282ea3d`.
- `fun_lifecycle.bin`, 142,500 bytes, SHA-256
  `4ee622ecb1f3e3d2c3f6b28662dbacbcf9a0b2f528aa2961346ac37c8313866d`.
- `fun_state.bin`, 172,500 bytes, SHA-256
  `af9e3beccfbc84f9d4920185d40c0dc486764d15b5b61a26c5abde990a215475`.
- `telemetry.bin`, 960,000 bytes, SHA-256
  `ac57d3b50b67a0018c42021b58139e74593e17c8689e908ea3addda86c0feefe`.
- `shim.log`, 219 bytes, SHA-256
  `55657bc58ad3e6bc18d134ae058f2078202da1211687caa889cab0e841872ff3`.
- Synthetic profile fixture SHA-256:
  `17f794f9752f355c955e28941685acc766ac6734e66a40936f684e8d4e5cd82c`.
- Installed profile before and after the run SHA-256:
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
- The isolated Xvfb smoke passed; repository and mounted executable/DAT
  hashes matched, and the Wine entrypoint exited with status 0. Diagnostic
  PPM frame directories were removed after trace verification.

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
