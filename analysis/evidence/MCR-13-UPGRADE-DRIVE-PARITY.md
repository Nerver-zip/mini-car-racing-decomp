---
title: "MCR-13 driving parity with purchased engine, tire and armor levels"
summary: "Original-vs-native per-tick comparison of driving (position, planar velocity, health) for garage-bought engine, tire and armor levels on model 0, with the two earlier tick-504 and tire-5 divergences traced to control errors. Native physics was not changed."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - upgrades
  - physics
  - qa-harness
---

# MCR-13 driving parity with purchased upgrades (round 19)

Date: 2026-12-10. Canonical Original: `AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, run on the
isolated headless Wine runner (`analysis/scripts/run-mcr03-wine.sh`) with the
QA shim. Runs are under the ignored `analysis/raw/qa-harness/<run>/`; none is
committed.

## Method

- Input: the recorded Original key spans (manifest `p0_keys`), replayed natively
  by `analysis/qa_harness/fun_pair_replay.cpp` with the production physics
  (`OriginalVehicleParameters::from_model_index` with the levels).
- Comparison: `analysis/qa_harness/fun_drive_compare.py RUN --native-bin BIN --levels E,T,A`,
  per tick, `x`, `y`, `vx`, `vy`, health (tolerance 2e-5, the script's default).
- Level guard (new, round 19): the script now reads the engine and tire levels
  back from the tick-504 snapshot (`fun_upgrade_car.bin`, decoded to `+0x848`
  and `+0x868`) and refuses to compare when `--levels` does not match
  (`--skip-level-check` disables it). The native levels are matched with
  `analysis/raw/qa-harness/bin/upgrade_native_dump` built from
  `analysis/qa_harness/upgrade_native_dump.cpp`.

## Observed

Max absolute error over the whole run (native minus Original), first tick over
tolerance: none in any run. Health was equal at every recorded health change.

| Run | Levels (snapshot-verified) | Ticks | max `x` / `y` / `vx` / `vy` | Barrier health changes (Original, equal natively) |
| --- | --- | --- | --- | --- |
| `mcr13-t-m0-l0-straight` | engine 0, tire 0, armor 0 | 1100 | 1.7e-6 / 1.0e-6 / 2.5e-6 / 1.8e-6 | 658 (52), 692 (50) |
| `mcr13-t-m0-m5-straight` | engine 5, tire 0, armor 0 | 1100 | 1.9e-6 / 5.7e-7 / 2.5e-6 / 2.0e-6 | 616 (51), 643 (49) |
| `mcr13-t-m0-t5a5-straight` | engine 0, tire 5, armor 5 | 1100 | 1.6e-7 / 1.3e-7 / 4.4e-7 / 4.4e-7 | 658 (152), 681 (148), 698 (147) |
| `mcr13-t-m0-m3t0-curve` | engine 3, tire 0, armor 0 | 1000 | 1.4e-7 / 8.5e-8 / 1.1e-7 / 2.0e-7 | 630 (53) |
| `mcr13-t-m0-m3t2-curve` | engine 3, tire 2, armor 0 | 1000 | 1.2e-7 / 8.8e-8 / 5.6e-8 / 1.1e-7 | 630 (53) |
| `mcr13-t-m0-m3t5-curve` | engine 3, tire 4 (requested 5), armor 0 | 1000 | 1.3e-7 / 9.2e-8 / 9.6e-8 / 1.0e-7 | 630 (51) |
| `mcr13-t-m0-m5t5-curve` | engine 5, tire 5, armor 0 | 1000 | 1.4e-7 / 1.3e-7 / 6.4e-7 / 6.2e-7 | 616 (51), 997 (50) |
| `mcr13-t-m0-m0t5-curve` | engine 0, tire 5, armor 0 | 1000 | 1.4e-7 / 9.0e-8 / 7.9e-8 / 5.8e-8 | 648 (51) |

Numbers from `fun_pair_replay` rebuilt on 2026-12-10 against the current
`libmcr_vehicle_simulation.a`; summary in the scratchpad `drive_summary.json`.

- Straight runs (throttle held from tick 500): acceleration from rest is
  reproduced for engine 0 and 5. Engine 5 peaks at 2.62 planar speed (tick 615,
  just before the barrier) and engine 0 at 2.01 (tick 657). The stored top speed
  (`+0x848`, 5.0 for engine 0 and about 11.0 for engine 5) is not reached before
  the barrier, so driving top speed is not verified.
- Armor 5 (`t5a5-straight`): three barrier contacts, health 160 to 152, 148, 147,
  all equal to native.
- Curve runs: steering, braking and barrier contact with engine 3 at tires 0, 2
  and 4, and with engine 5 and engine 0 at tire 5, all within 1e-6.
- Guard (observed): `fun_drive_compare.py analysis/raw/qa-harness/mcr13-t-m0-m3t5-curve --levels 3,5,0`
  exits 1 with `purchased engine/tire levels [(3, 4)] (tick-504 snapshot) differ from the requested 3,5`.

## Resolved divergences (control errors, no native change)

1. Round 12 `mcr13-upgrade-drive-m0-m3b` "level 0 diverges at tick 504". The
   Original in that run was engine 3, so comparing it at level 0 is a control
   error. Native `3,0,0` matches it exactly (1.6e-6), and the true level-0
   capture `mcr13-t-m0-l0-straight` matches native `0,0,0` (1.7e-6).
2. Round 19 `mcr13-t-m0-m3t5-curve` "first mismatch at tick 631, friction limit
   off by 1/1.23". The requested tire 5 was not what the game bought. The
   tick-504 snapshot has `+0x868 = 414a69e4` (12.6509), which is engine 3 with
   tire 4 (5.527 times 1.23 to the fourth power). With the observed levels the run
   matches natively (table above). The friction-scale hypotheses from that
   investigation are withdrawn: no tire-dependent friction factor is needed.
   Native `3,5,0` does differ from the Original (first mismatch tick 631, x
   0.035), so tire level does matter in the curve; it was the wrong input.

## Prepared (test and tooling)

- `tests/test_fun_drive_compare.py` (`fun-drive-compare-unit`): the level guard
  against a fake dump runner, four cases, no assets.
- `tests/combat_scenario_test.cpp` (`combat-scenario`): two pinned straight-drive
  traces from rest, full throttle 500 to 620 at the fixture pose, asset-free.
  `motor 3 (snapshot tire 4)`: ticks 504 to 620, 30 rows. `motor 5, tire 0`: ticks
  504 to 612 (trimmed before the barrier at 616), 28 rows. Both at worst error
  below 1e-15 against the stored rows. Mutants confirm sensitivity to engine:
  engine 4 in place of engine 3 fails the check.

## Inferred

- Tire level does not change straight-line motion in this range. A native scratch
  mutant replays the motor-3 straight trace at tire 5 and still matches (within
  the 1e-6 tolerance), so the straight pin constrains engine only. Tire
  sensitivity appears in the curve (the 3,5 mismatch above).
- The curve runs are verified by the Wine comparison script, not by a C++ pinned
  trace: they span 1000 ticks with steering and braking and were not transcribed
  into `combat_scenario_test.cpp`.

## Not verified

- Driving top speed, uphill and downhill (world 47 ramp), oil and glue contact
  with upgraded tires, collision recovery with upgraded armor, and the armor
  effect beyond the recorded barrier contacts.
- Models other than 0 in driving. Items 2 (moving-target weapons) and 3 (nitro,
  jumpjets on other models and levels) were not run in this round.

## Reproduce

```bash
c++ -std=c++20 -O1 -Iinclude -o analysis/raw/qa-harness/bin/upgrade_native_dump \
  analysis/qa_harness/upgrade_native_dump.cpp build/agent-qa/libmcr_vehicle_simulation.a build/agent-qa/libmcr_core.a
python3 -I analysis/qa_harness/fun_drive_compare.py analysis/raw/qa-harness/mcr13-t-m0-m3t5-curve \
  --native-bin build/agent-qa/fun_pair_replay --levels 3,4,0
python3 -I tests/test_fun_drive_compare.py
cmake --build build/agent-qa --target mcr_combat_scenario_tests -j3 && ./build/agent-qa/mcr_combat_scenario_tests
```
