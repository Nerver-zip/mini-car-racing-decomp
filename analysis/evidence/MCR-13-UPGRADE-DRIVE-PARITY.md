---
title: "MCR-13 driving parity with purchased engine, tire and armor levels"
summary: "Original-vs-native per-tick comparison of driving (position, planar velocity, health) for garage-bought engine, tire and armor levels: model 0 (round 19) and models 1 to 7 at levels 5/5/5 with throttle, steering both ways, braking and reverse (round 20, worst error 8.0e-7). The earlier tick-504 and tire-5 divergences were control errors. Native physics was not changed; the level guard now checks armor too."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - upgrades
  - physics
  - qa-harness
---

# MCR-13 driving parity with purchased upgrades

Updated 2026-12-11. Canonical Original `AsphaltDuell.exe`, SHA-256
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

## Models 1 to 7 at levels 5/5/5 (round 20)

Runs: `analysis/raw/qa-harness/mcr13-upg-m<N>-555-drive` (ignored), N = 1 to 7. Capture:
`fun_upgrade_runtime.py --model N --motor 5 --tires 5 --armor 5 --gap 4 --max-tick 900`
with P0 keys (half-open spans, shim masks): `500:540:0x01`, `540:580:0x05`, `580:620:0x01`,
`620:660:0x09`, `660:700:0x02` (brake), `700:760:0x02` (reverse), `760:800:0x06` (reverse with
left), `800:840:0x0a` (reverse with right). Replay: `fun_drive_compare.py RUN --native-bin
analysis/raw/qa-harness/bin/fun_pair_replay --levels 5,5,5` (default tolerance 2e-5), 900 ticks.

Observed (Original telemetry; `drive_compare.json` in each run directory):

| Model | Max health `+0x904` (base) | Top speed `+0x848` | Max abs error x / y / vx / vy | Health changes (Original, equal natively) | Min and max forward speed |
| ---: | --- | ---: | --- | --- | --- |
| 1 | 160 (60) | 4.319 | 8.0e-9 / 2.4e-8 / 4.8e-8 / 9.8e-8 | 150 at 823 | -2.36 (822) / 2.63 |
| 2 | 180 (80) | 3.727 | 4.4e-8 / 6.5e-8 / 1.4e-7 / 2.2e-7 | 170 at 865, 167 at 867 | -2.37 (824) / 2.82 |
| 3 | 200 (100) | 7.235 | 2.8e-8 / 3.1e-8 / 6.2e-8 / 8.3e-8 | 190 at 812 | -2.81 (762) / 2.78 |
| 4 | 200 (100) | 6.577 | 1.7e-8 / 2.0e-8 / 9.0e-8 / 4.0e-8 | 193 at 850 | -2.95 (839) / 3.06 |
| 5 | 180 (80) | 7.674 | 7.5e-8 / 3.7e-7 / 2.2e-7 / 8.0e-7 | 172 at 788 | -3.25 (766) / 3.37 |
| 6 | 180 (80) | 7.893 | 3.3e-8 / 7.2e-8 / 1.3e-7 / 1.2e-7 | 170 at 786, 165 at 835 | -3.37 (766) / 3.60 |
| 7 | 180 (80) | 8.331 | 3.4e-8 / 8.6e-8 / 1.5e-7 / 1.3e-7 | 170 at 811 | -3.57 (769) / 3.96 |

- **Result (observed, bounded):** every model matches over 900 ticks with no first mismatch at 2e-5.
  The worst error is 8.0e-7 (model 5, vy). At a 2e-7 tolerance model 5 first differs at tick 788, the
  tick of its health change, so the error grows across a contact and is not a per-tick offset.
  Reverse reaches -2.4 to -3.6 units/s on every model, so reverse, braking and steering in both
  directions are exercised on each (telemetry: steer target -1 and +1 on the steered spans).
- **Level check (observed):** the snapshot's engine and tire levels read back as 5 and 5 for every run
  (`observed_levels`). Armor is checked by the new guard: the snapshot max health `+0x904` equals the native
  `model base + 20 * armor` at armor 5 in every run; the bases above agree with the earlier armor runs.
- **Armor field (observed):** `+0xac0` reads 1 in every purchased snapshot, at levels 0 to 5 alike. It is
  not the armor level, and `fun_upgrade_runtime.py` now says so in its decode. The purchased armor is read
  from `+0x904`.
- **Guard change (native tooling, not physics):** `fun_drive_compare.py` now also refuses to compare when the
  requested armor does not reproduce the snapshot max health (`check_purchased_armor`). Checked: armor 4
  requested for a run bought at 5 fails closed with the max-health message. The older model-0 runs still
  pass (`mcr13-t-m0-t5a5-straight` at `0,5,5`), and `mcr13-t-m0-m3t5-curve` still fails at `3,5,0`.
  `tests/test_fun_drive_compare.py` has six cases and passes.
- **Pinned regression:** `tests/fun/fun_upgrade_drive_asset_test.cpp` (ctest `fun-upgrade-drive-local-asset`)
  has the table `model_drive_cases`: the tick-0 pose of each run, the Original x, y, planar vx and vy at
  ticks 540, 600, 660, 720, 780, 840 and 899, and the health at 899. It drives the production participant
  with the same key script and checks every row within 2e-5. It passes on the canonical DAT and returns 77
  without it (checked).
- **Test-helper hazard (inferred, not a production path):** `production_participant` writes the starting
  health from the levels it has when it is called. A caller that sets the levels afterwards keeps the
  armor-0 start while the car's parameters are armor 5. The pinned test therefore recomputes the start from
  `OriginalVehicleParameters::from_model_index(model, 5, 5, 5)`. No `src/` or `apps/` code sets levels after
  this call (checked by grep), and `fun_pair_replay` sets them before building the car.

Not in this section: model 0 at 5/5/5 with this key script; other levels per model; slopes; top speed;
collision recovery; armor absorption beyond the recorded health changes, whose sources are not attributed.

## Prepared (test and tooling)

- `tests/test_fun_drive_compare.py` (`fun-drive-compare-unit`): the level guard
  against a fake dump runner, four cases, no assets.
- `tests/fun/combat_scenario_test.cpp` (`combat-scenario`): two pinned straight-drive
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

## Additional driving observations and limits

- Upgraded collision recovery remains open beyond the recorded health changes.
- **Steady-state top speed (observed, 2026-12-11):** `mcr13-r223-topspeed-a` (model 0 at levels 0/0/0 on world 47 from `(-7, 2.4, 0.5)`, throttle `500:900:0x01`): reaches steady-state terminal speed (`peak_vx = 2.042714`, flat steady-state `2.0083` at tick 899), matching `fun_pair_replay` across all 450 ticks (500–949) within `9.86e-9` X, `1.19e-7` Z, `4.17e-8` VX, `0.0` health.
- **Slope high-speed brake and reverse (observed, 2026-12-11):** `mcr13-r222-slope-reverse-a` (model 0 at levels 3/3/0 on world-47 ramp, throttle `500:750:0x01` up to `vx = +2.2131`, then brake/reverse `751:1000:0x02` through zero to `vx = -2.3586`). Native `fun_pair_replay` (`FUN_PAIR_LEVELS=3,3,0`) matches all 500 ticks (500–999): `max_x = 1.29e-9`, `max_y = 0.0`, `max_z = 1.49e-8`, `max_vx = 2.07e-9`, `max_vy = 0.0`, `max_h = 0.0`.
- **Reverse into barrier (observed, 2026-12-11):** `mcr13-r224-rev-barrier-b` (model 0 at levels 3/3/0 on world 41, reverse `500:850:0x02` hitting the south barrier at ticks 769 `60 -> 55` and 811 `55 -> 54`). Native `fun_drive_compare.py` matches all 850 ticks (`first_diff_tick: null`, max X `9.87e-8`, Y `8.06e-8`, VX `1.15e-7`, VY `8.97e-8`, health `0.0`).
- **Course oil with upgraded tires (observed, 2026-12-11):** `mcr13-c49-oil-t5-a` (`fun_upgrade_runtime.py --model 0 --motor 0 --tires 5 --armor 0`, `FUN_COURSE_RESOURCE=49`, prepared pose `-269413,-6122852,0,0,1000000,0` at tick 499, `--p0-key 500:700:0x01`). Observed `accel_868 = 25.33775` (Tire level 5) and world-49 course oil contact at tick 539 (`recovery_timer = 180`). Native `fun_pair_replay` (`FUN_PAIR_LEVELS=0,5,0`) matches across all 201 ticks (500–700): `max_x = 4.45e-9`, `max_y = 0.0`, `max_vx = 1.73e-8`, `max_vy = 0.0`.
- **Glue with upgraded tires (observed, 2026-12-11):** `mcr13-r214-glue-t5-a` (`fun_upgrade_runtime.py --model 4 --motor 0 --tires 5 --armor 0`, `FUN_PREPARE_REAR=3`, drop at 500:506, forward 507:540, reverse 541:700). Native `fun_drive_compare.py` with `FUN_PAIR_REAR_ID=2` (`--levels 0,5,0`) matches all 700 ticks bit-exact (`x: 0.0`, `y: 0.0`, `vx: 1.88e-21`, `vy: 0.0`, `first_diff_tick: null`).
- Models 1 to 7 are driven at levels 5/5/5 only (round 20, above). Model 0 at 5/5/5 is now also verified (`mcr13-r216-m0-555-a`, 1200 ticks including barrier impacts at 616 and 640, `first_diff_tick: null`, max XY `1.60e-6`, max V `2.64e-6`, health `0.0`), and on the world-47 ramp (`mcr13-r218-ramp-555-a`, 500 ticks 500–999, max X `3.81e-8`, Y `6.21e-8`, Z `5.96e-8`, VX `1.22e-7`, VY `2.19e-7`, including barrier impact `160 -> 150`; health differs only at tick 930 where Original drove over a world-47 Armor Up). Other levels on models 1 to 7, and Nitro and Jumpjets on other models and levels, were not run.

## R229 purchased armor and respawn on world 46

**Observed.** In `mcr13-r229-armor5-hazard-e` the canonical build identified
above ran the solo Capture the Flag garage route with a model-0 Micro. Five armor purchases, no motor, tire or
special purchase. The QA shim selected resource 46 and placed the car, facing
+X, at (1.03138, -0.99992, 0) at tick 499. No health, timer, cause or score
was injected. The garage result is checked via `+0x904 = 160` at 504.
The value at `+0xac0` remains 1, as it does at the other armor levels.
The equipment slot at `+0xb09` is empty. This tests the armor upgrade,
separately from the Active Armor special.

| P0 tick | Health | Active | Source | Signed clock |
| --- | ---: | --- | ---: | ---: |
| 480 | 160 | yes | -1 | -482 |
| 499 | 140 | yes | 0 | 40 |
| 523, 547, 571, 595, 619, 643 | 120, 100, 80, 60, 40, 20 | yes | 0 | 40 |
| 667 | 0 | yes | 0 | 40 |
| 691 | -20 | no | 0 | 40 |
| 810 | -20 | no | 0 | -79 |
| 811 | 160 | yes | -1 | -80 |
| 852, 876 | 140, 120 | yes | 0 | 40 |
| 899 | 120 | yes | 0 | 17 |

**Comparison.** `fun-upgrade-drive-local-asset` pins the R13 base-health
control and the armor-5 transitions above, including each intervening
inactive update. The replay starts with the observed grid position rounded to
micro-units, infers a pre-tick-0 clock of -1 and applies the pose at 499.
The two-car replay tool parks its unused second car, disables pair contact
and compares only P0. Over 480–899 (420 ticks), all observed player integer
fields, protection and signed clock agree. Planar position and velocity are
within `1e-6`. This is one stationary world-46 hazard, one car model and
one maximum-level upgrade. Other cause combinations and respawn locations are open.

**Capture checks.** Attempts a and b missed the menus. The shim in c reached
`STATE=DONE` with 900 updates, but a timed Return input ran before the window
appeared, so the runner exited 1. The checker rejects that run. For a slow
start the optional `--startup-delay` moves the whole click schedule together
and omits that fixed Return. The default route is unchanged. Run e used the
command below, with a delay of 225 s and 12 s between garage clicks. All
readiness gates matched and the runner exited 0 with verified hooks and a
restored profile hash. The files `fun_duel_emp.bin`, `fun_duel_special.bin`
and `fun_upgrade_car.bin` were byte-identical in c and e. Only e counts as
a successful armor-5 capture. Both d and e used shim SHA-256
`4b2f939e622279a5cf1d49eee95531282ca9718271caafcebd2a2527004a519e`.

**Lower-health control.** In `mcr13-r229-armor5-hazard-d` (delay 145 s, gap
10 s) only the equivalent of one armor purchase took effect. Several timed
clicks preceded garage readiness. The manifest requests level 5, but
`+0x904` and initial health read 80, consistent with model 0 at level 1.
The runner exited 0 and the profile hash was restored. The car reached 0 at
571, -20 at 595, reactivated with 80 at 715 and was destroyed again at 852.
All 420 player and clock samples agree at level 1. The checker rejects this
capture as level 5. Add `--armor-run 1 analysis/raw/qa-harness/mcr13-r229-armor5-hazard-d`
to include the control.

**Reproduce.** Use a fresh name, the local gate references and the shim from
the [damage replay instructions](MCR-13-DAMAGE-HANDLING-EFFECTS.md).
The headless isolation smoke must succeed first.

```sh
bash analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt &&
python3 analysis/qa_harness/build_shim.py &&
python3 analysis/qa_harness/fun_upgrade_runtime.py --name mcr13-r229-repeat \
  --model 0 --motor 0 --tires 0 --armor 5 --max-tick 900 \
  --shim FUN_COURSE_RESOURCE=46 --shim FUN_PREPARE_POSE_TICK=499 \
  --shim FUN_PREPARE_POSE=1031380,-999920,0,0,1000000,0 \
  --shim FUN_DUEL_EMP_TRACE=1 --shim FUN_DUEL_SPECIAL_TRACE=1 \
  --timeout 650 --iso /mnt/asphalt --gate-timeout 80 --gap 12 --startup-delay 225 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r13-upg-refs-t3a3
python3 analysis/qa_harness/check_fun_damage_replays.py \
  --native-bin analysis/raw/qa-harness/bin/fun_pair_replay \
  --armor-run 5 analysis/raw/qa-harness/mcr13-r229-repeat
```

## Reproduce

```bash
c++ -std=c++20 -O1 -Iinclude -o analysis/raw/qa-harness/bin/upgrade_native_dump \
  analysis/qa_harness/upgrade_native_dump.cpp build/agent-qa/libmcr_vehicle_simulation.a build/agent-qa/libmcr_core.a
python3 -I analysis/qa_harness/fun_drive_compare.py analysis/raw/qa-harness/mcr13-t-m0-m3t5-curve \
  --native-bin build/agent-qa/fun_pair_replay --levels 3,4,0
python3 -I tests/test_fun_drive_compare.py
cmake --build build/agent-qa --target mcr_combat_scenario_tests -j3 && ./build/agent-qa/mcr_combat_scenario_tests
```
