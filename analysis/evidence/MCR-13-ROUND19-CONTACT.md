---
title: "MCR-13 round 19: faster separating vehicle contact"
summary: "Two prepared original contact captures and native replay; separating contact at speed 1.95 matches within the stated comparison scope."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - combat
  - vehicle-collision
---

# MCR-13 round 19: faster separating vehicle contact

**Reference:** AsphaltDuell.exe SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`, as recorded by both
capture manifests. `FUN_0040d9b0` (RVA `0xd9b0`) is the original pair collision handler;
the collision trace records its pre- and post-call vehicle bodies. The sign computation is
in `analysis/qa_harness/fun_collision_sign.py` and follows the velocity/normal operations at
VA `0x40e0bf..0x40e1e2`. Both runs reported verified hooks, race entry, runner exit 0 and
profile restored. Captures and reports are in ignored local `analysis/raw/qa-harness/`.

**Preparation:** two model-0 cars, world 41, no purchases. P1 uses the scripted Up key for
race ticks 480 through 699. At tick 560 the shim moves P0 to the specified position and
heading before the original update; the original collision handler remains in control. No
health or velocity is injected. A native pilot incorrectly predicted the leader's position;
its cause has not been established. Run `a` placed P0 ahead and produced an approach, not a
separating contact. Its original trace supplied the placement for run `b`.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r19-sep-fast-b \
  --buy none --model 0 --p1-key 480:700:0x01 \
  --pose-um 4852646,-1640000,0,1570796,0,1000000 --pose-tick 560 \
  --end-tick 700 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r19-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 analysis/qa_harness/fun_collision_sign.py analysis/raw/qa-harness/mcr13-r19-sep-fast-b
python3 analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-r19-sep-fast-b \
  --native-bin /tmp/mcr-r19-pair --model0 0 --model1 0 --weapon -1 --rounds 0 \
  --fire-tick 560 --hold-until 560 --end-tick 700 --world 41 --collision --pose-at
```

Run `a` used the same command with name `mcr13-r19-sep-fast-a` and pose Y `-1430000`.
The replay outputs `pair_compare.json` and `native_pair_replay.csv` remain in each run directory.

**Observed, run b:** before the tick-560 call, P1 is at Y -1.565246065 with planar Y velocity
1.950625063, and posed P0 is at Y -1.64 with zero planar velocity. The handler changes both
bodies; `c = +1` for both victims. The next call, tick 561, has `c = -1` and P0/P1 health
60 to 58 / 60 to 54. The sign tool counts two contact calls in the trace. **Differential:**
the native replay compares ticks 560..700 (141 rows per participant); health is exact, maximum
absolute XY error 5.9e-8 and planar velocity error 7.6e-8, within the comparator's 1e-6
vehicle-field tolerance. These are bounded values, not bit-exact fidelity.

**Observed, run a:** P0 is ahead at Y -1.43 at tick 560; all 21 changed contact calls have
`c < 0`. Both health values match across 141 compared rows; maximum position error 3.3e-8 and
velocity error 2.2e-7. This is an additional approach case, not separating evidence.

**Limits:** these are prepared contacts on one flat course, same model and upgrade levels,
without a Ram-Booster. Other angles, model combinations, higher speeds and the original
live-race integration remain open. This does not establish audio or spark parity. The input
schedule is scripted, and no inference is made about autonomous drivers.

**QA correction:** `fun_pair_compare.py` previously returned success with empty per-player
reports if the requested comparison window contained no overlapping rows. It now rejects a
missing participant with a nonzero exit. `tests/test_fun_pair_compare.py` covers an empty
window, one missing participant and a valid two-participant comparison.

## Round 20: prepared Ram-Booster source on the separating contact

`mcr13-r20-ram-sep-a` repeats run `b` with the shim configured to set P0's `+0xb08`
source flag to 1 at the first race update (`FUN_PREPARE_RAM_BOOSTER=0`,
`FUN_PREPARE_RAM_TICK=0`). This is a **prepared flag**, not a garage purchase. The shim
log records the write; the collision trace records P0 `+0xb08 = 1` at tick 560. Pinned
EXE and DAT hashes are recorded in the manifest; the runner reports verified hooks,
race entry, exit 0 and a restored profile. The original handler still processes the pair.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r20-ram-sep-a \
  --buy none --model 0 --p1-key 480:700:0x01 \
  --pose-um 4852646,-1640000,0,1570796,0,1000000 --pose-tick 560 \
  --end-tick 700 --shim FUN_PREPARE_RAM_BOOSTER=0 --shim FUN_PREPARE_RAM_TICK=0 \
  --special-trace --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --iso /mnt/asphalt
python3 analysis/qa_harness/fun_collision_sign.py analysis/raw/qa-harness/mcr13-r20-ram-sep-a
python3 analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-r20-ram-sep-a \
  --native-bin /tmp/mcr-r19-pair --model0 0 --model1 0 --weapon -1 --rounds 0 \
  --fire-tick 560 --hold-until 560 --end-tick 700 --world 41 --collision --pose-at
```

**Observed:** the first changed call at tick 560 has `c = +1` for both victims, with P0's
source flag set; the tick-561 contact has `c = -1`. At 561 P0 health drops 60 to 58,
P1 60 to 32; in the unboosted run `b`, P1 drops 60 to 54. **Differential:** health
matches exactly for both participants over ticks 560..700 (141 rows); maximum position
and planar velocity differences are 5.9e-8 and 7.6e-8. The result covers the prepared
source byte on this pair only, not natural activation or the full garage-to-race flow.

**QA correction:** the first replay used collision inputs from the first trace row, which
preceded the prepared flag write, and incorrectly gave P1 health 54 rather than 32 at 561.
`collision_env` now reads the pre-call bodies at the prepared tick, fails if that tick is
absent, and passes the source flag for both participants. The focused Python regression
checks the selection and both flags. The earlier failed output was replaced by the corrected
`pair_compare.json` and native replay in the ignored run directory. This is a replay setup
fix; no native game collision behavior changed.
