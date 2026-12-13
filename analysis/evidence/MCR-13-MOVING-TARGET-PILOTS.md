---
title: "MCR-13 moving-target pilots: front weapons and rear items against a driven second car"
summary: "Original (headless Wine, one capture per scenario) and native replays of front weapons fired at a second car that drives across the line of fire. EMP-Missile hits the moving P1 at tick 541 with the EMP flag, Swarmer hits it three times (536-538, kill), and a Disruptor hit at 536 is one penetration. Each native replay matches health, EMP state, positions and velocities exactly and projectile fields within 4.9e-7. The pre-screen step used the native replay only; each capture is a single run. The engine-level-3 drive on models 3 and 4 matches the Original over 900 ticks, and the Nitro and Jumpjets boost on those models is verified (bounded, scenario 5). Round 20 adds mine, oil and EMP-mine contacts with a moving P1 (native exact, 142 rows each). A natural car-to-car contact matches through tick 627 and then diverges at 628 (open)."
category: evidence
status: current
tags:
  - evidence
  - combat
  - parity
  - moving-target
  - qa-harness
  - mcr-13
---

# MCR-13 moving-target pilots

Pinned `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Labels: **observed** = Original capture replayed by `analysis/qa_harness/fun_pair_compare.py`;
**inferred** = read from the native pre-screen, not confirmed by an Original run.

## Geometry and method

- World 41, P0 garage-bought weapon, P0 model 4 (EMP-Missile, Swarmer, and the Disruptor on model 3).
  P0 is posed at `5482646,-2139000,0,3141593,-1000000,0` at tick 499 (facing -X, the stored Homing geometry).
  P1 is model 0, starts at its grid cell `(4.853, -2.439)` facing +Y, and is driven forward by
  `--p1-key 500:560:0x01`. P1 reaches the fire line `y = -2.139` at about tick 541 and crosses it at
  about 1.8 units/s, so a fire at 504 misses, as the native pre-screen shows.
- Fire tick: the poll-aligned key span is chosen natively before capture. A copy of the run directory
  has its P0 key span replaced and is replayed with `fun_pair_compare.py`
  (`analysis/raw/qa-harness/bin/fun_pair_replay`, built from `analysis/qa_harness/fun_pair_replay.cpp`
  against `build/agent-qa`). Only the chosen span was captured in Wine.
- Capture: `analysis/qa_harness/fun_purchase_contact_run.py` (headless `run-mcr03-wine.sh`, readiness gates
  from `mcr13-r11-calib-armor-a`). The isolation smoke passed before each launch; the profile hash
  `4cf7647c` was checked before and after each run and restored.

Round 20 moving runs use the glue layout: P0 model 4 posed at `4852646,-2100000,0,1570796,0,1000000` (tick 499),
P1 model 0 from its grid cell `(4.853, -2.439)` driving up `500:599:0x01`. Each is captured with
`fun_purchase_contact_run.py --buy defense:N --model 4 --pose-um ...` (gated, `mcr13-r11-calib-armor-a`) and replayed with
`fun_pair_compare.py --rear-id N-1 --pose-at --collision`. The natural run has no `--pose-um` and no `--pose-at`.

## Results

| Run (raw, ignored) | Weapon, ID, model | P0 key span | Original P1 health | Native P1 health | Ticks compared | Max error | First mismatch |
| --- | --- | --- | --- | --- | ---: | --- | --- |
| `mcr13-emp-moving-a` | EMP-Missile 6, model 4 | `500:506:0x40` | 60 to 60 (no hit) | 60 (no hit) | 402 | pos 0.0, projectile 4.9e-9 | none (miss at 504 fire) |
| `mcr13-emp-moving-b` | EMP-Missile 6, model 4 | `516:518:0x40` | 60 to 50 at 541 | 60 to 50 at 541 | 391 | pos 0.0, vel 1.1e-16, projectile 4.9e-9 | none |
| `mcr13-swarmer-moving-a` | Swarmer 5, model 4 | `500:506:0x40` | 60, 40 at 536, 20 at 537, 0 at 538 | same | 402 | pos 2.2e-16, vel 3.3e-16, projectile 2.4e-7 | none |
| `mcr13-disruptor-moving-a` | Disruptor 8, model 3 | `510:512:0x40` | 60 to 40 at 536 (one hit) | same | 397 | pos 0, vel 3.7e-21, projectile 4.9e-9 | none |
| `mcr13-glue-moving-a` | defense:3 glue, P0 model 4, P1 model 0 driving up | P0 drop `500:506:0x85` | glue flag at 542, P1 speed 1.43 to 0.04 at 543 | same | 142 | pos 9e-10 (P0), 0 (P1), vel 3e-21 | none |
| `mcr13-cluster-moving-a` | defense:5 cluster, P0 model 6, P1 model 0 driving up `640:680` | P0 drop `500:506:0x85` | 60 to 40 at 668 (speed 1.06), 40 to 20 at 687 | same | 302 | pos 1.1e-8 (P0), 0 (P1), projectile 5e-9 | none |
| `mcr13-mine-moving-a` | defense:1 mine, P0 model 4, P1 model 0 driving up (round 20) | P0 drop `500:506:0x85`, prepared pose (4.853, -2.100) | 60 to 30 at 541 (P1 at 1.37 units/s before the hit) | same | 142 | pos 9.2e-10 (P0), 0 (P1 x); vel 1.2e-9 (P0), 2.8e-21 (P1 vx) | none |
| `mcr13-oil-moving-a` | defense:2 oil, P0 model 4, P1 model 0 driving up (round 20) | same as the mine run | no damage; P1 speed 1.43 (542) to 1.13 (545) | same | 142 | pos 3.6e-9 (P0), 1.9e-8 (P1 y); vel 3.0e-8 | none |
| `mcr13-emp-mine-moving-a` | defense:4 EMP mine, P0 model 4, P1 model 0 driving up (round 20) | same as the mine run | 60 to 50 at 541 at 1.40 units/s; EMP flag and counter 360 from 541 | same | 142 | pos 4.8e-9 (P0), 1.9e-8 (P1 y); vel 3.7e-8; EMP fields exact | none |
| `mcr13-mine-natural-a` | defense:1 mine, P0 model 4, no prepared pose; P0 `500:506:0x81`, `506:640:0x01`; P1 `500:580:0x09`, `580:640:0x01` (round 20) | P1 and P0 meet at 584 (car to car, P1 60 to 55, P0 100 to 94); P1 never reaches the mine | after the round-21 call-order fix: health exact, pos about 1e-8, vel about 1.6e-7 (before the fix: exact through 627, first mismatch at 628, P0 health 85 Original and 78 native; see [MCR-13-NATURAL-CONTACT-ORDER.md](MCR-13-NATURAL-CONTACT-ORDER.md)) | same | 143 | none after the fix | none |

Tolerance on projectile fields 2e-5 (`fun_pair_compare.py`). Counts of shots and EMP fields match on every row.

### Interpretation

- **EMP-Missile moving target (observed, native-exact):** the moving P1 takes the hit at 541 (60 to 50).
  The EMP flag is set at 541 with counter 360 on both sides (`emp_mask` identical on all 391 rows).
  The P0 fire at 504 misses the car in the Original and in the native replay (`mcr13-emp-moving-a`), so the
  hit depends on fire timing and is not a parameter artefact.
- **Swarmer moving target (observed, native-exact):** three fan shots hit the moving P1 at 536, 537 and 538
  (60 to 40 to 20 to 0). The car is destroyed at 538 in both. The stored parked-target volley
  (`mcr13-swarmer-m4-b`) hit at 535 and 536 with a different P0 pose, so the hit ticks are not compared
  directly with it.
- **Disruptor penetration of a moving car (observed, native-exact):** one projectile of the two-shot Disruptor
  (slot 0, y -2.168) hits P1 at 536 and P1 keeps moving. The other projectile (y -2.108) misses. No second hit
  occurs in either run. This is one moving-target penetration; a second moving car is not captured.

- **Glue, moving car at 1.43 units/s (observed, native-exact):** P0 drops glue at its tick-504 pose (4.853,
  -2.100). P1 drives up and reaches the glue at tick 542. The glue flag and speed collapse (1.43 to 0.04 at
  543) match, and the position rows are exact for 142 ticks. This differs from the stored contact
  (`mcr13-glue-m4-rear-b`, flag at 601 at about 1.9 units/s) by contact speed and glue position.
- **Cluster fragments on a moving car (observed, native-exact):** P0 drops the cluster at tick 504
  (`defense:5`, model 6). The mine expires at 612 and eight fragments fly out. P1 drives up from 640 to 680
  and is hit at 668 at 1.06 units/s (60 to 40) and at 687 (40 to 20). The native replay adds
  `--collision` and finds no P0-P1 contact (closest approach 0.30 at the start). The first hit
  registers, and P1 keeps its speed (1.02 to 1.06 across the hit).

- **Mine on a moving car (observed, native-exact, round 20):** P1 at 1.37 units/s hits the P0 mine at 541 (60 to 30)
  and is at 0.40 units/s on the next row. The Original's rear-object state was not traced in this run (no `--rear-trace`),
  so the mine's removal is not compared. The compare is `fun_pair_compare.py --rear-id 0 --pose-at --collision`.
- **Oil on a moving car (observed, native-exact, round 20):** P1 takes no damage. Its planar speed falls from 1.43 (542)
  to 1.13 (545) and stays between 1.1 and 1.4 to tick 620; the position and velocity rows match on all 142 ticks.
- **EMP mine on a moving car (observed, native-exact, round 20):** P1 60 to 50 at 541 with the EMP flag and counter
  360 from 541. The EMP fields match on every row (`--rear-id 3`).
- **Natural contact, not a mine (observed; diverges at 628):** P1 and P0 meet first. A car-to-car contact at 584 (P1
  60 to 55, P0 100 to 94) matches natively, including the post-call velocities (`collision_compare.py`, calls at 584,
  616, 628, 629 and 632). P1 is deflected and never reaches the mine (about one unit away at 624). From tick 628 the
  full-run replay differs. The Original's P0 loses 9 at 628 and 3 at 629, and its x velocity changes from 0.95 to -1.09
  within tick 628. The car-to-car call at 628 has zero impulse, so the change is not from that routine. Native P0 loses
  16 at 628 (velocity 0.49, 1.25), and native P1 loses 4 at 628, one tick before the Original's P1 loss at 629. The
  native P0 pre-call position at 628 already differs by about 2e-3 in x. The most likely source is a course-boundary
  contact near (5.85, -1.28); this is unverified because the run has no boundary trace. Open; not fixed.

## Scenario 5: engine level 3 drive, Nitro and Jumpjets (verified, bounded)

Captured with `analysis/qa_harness/fun_upgrade_runtime.py` (headless runner, gate refs
`mcr13-r13-upg-refs-m3`, 4 s garage gap, 900 ticks, throttle 500 to 900, purchased extra on
`--special`). The first two runs (`mcr13-nitro-m4-e3-a`, `mcr13-jump-m3-e3-a`) lacked
`FUN_EXTRA_TRACE=1` and `FUN_EXTRA_DIK=0x39`. Without the DIK the extra key never reached the
Original: there is no `fun_extra.bin` and the charge was not consumed. With both settings
(`mcr13-v5-nitro-m4-e3-b`, `mcr13-v5-jump-m3-e3-b`, shim config `FUN_EXTRA_TRACE=1`,
`FUN_EXTRA_DIK=0x39`) the press registers: the charge column of `fun_extra.bin` goes 1 to 0 at
tick 504 in both runs. The divergence seen in the first pair was a capture-configuration error on
the Original side; the native replay (which presses the extra) was correct for the motion the
Original actually produced.

| Run (raw, ignored) | Model, engine, extra | Original (observed) | Native replay | Ticks | Max error | First mismatch |
| --- | --- | --- | --- | ---: | --- | --- |
| `mcr13-nitro-m4-e3-a` (no DIK) | Van (4), engine 3, Nitro | no press reached the Original; speed 1.727 at 550, 2.599 at 600 | Nitro key pressed | 900 | x 0.633, y 0.673, vx 2.17, vy 1.65, health 10 | y at 505 |
| `mcr13-nitro-m4-e3-a` (no DIK) | same | same | extra key removed | 900 | x 0, y 0, vx 1e-6, vy 0, health 0 | none |
| `mcr13-jump-m3-e3-a` (no DIK) | Pickup (3), engine 3, Jumpjets | no press reached the Original; speed 1.830 at 550, 2.545 at 600 | Jumpjets key pressed | 900 | x 0.966, y 1.842, vx 1.695, vy 2.484, health 11 | y at 506 |
| `mcr13-jump-m3-e3-a` (no DIK) | same | same | extra key removed | 900 | x 4.7e-7, y 2.4e-7, vx 6e-7, vy 4.2e-7, health 0 | none |
| `mcr13-v5-nitro-m4-e3-b` | Van (4), engine 3, Nitro (ID 1, charge 1) | charge 1 to 0 at 504; speed 2.786 at 550, 3.348 at 600 | Nitro ID 1, key 500 to 505 | 900 | x 5.9e-7, y 2.5e-7, vx 9.2e-7, vy 5.4e-7, health 0 | none |
| `mcr13-v5-jump-m3-e3-b` | Pickup (3), engine 3, Jumpjets (ID 0, charge 1) | charge 1 to 0 at 504; launch `vz` 0.88; speed 0.088 at 550, 0.086 at 600 | Jumpjets ID 0, key 500 to 505 | 900 | x 2.5e-7, y 1.3e-7, vx 7.4e-7, vy 3.7e-7, z 1.7e-9, vz 1.0e-8, health 0 | none |

- **Engine level 3 (observed, native-exact):** the drive with no extra key matches the Original over
  all 900 ticks (worst 1e-6) on model 4 and model 3.
- **Nitro (observed, native-exact):** on model 4, level 3, the boosted drive matches over 900 ticks.
  The boost is visible in the Original: planar speed 2.786 at 550 against 1.727 without the press.
  `tests/fun/fun_upgrade_drive_asset_test.cpp` pins the boosted speeds at 550 and 600.
- **Jumpjets (observed, native-exact):** on model 3, level 3, the launch and the charge match over 900
  ticks; the launch `vz` residual is 5e-9. The Original's planar speed drops to 0.088 at 550 with the
  press (1.830 without it). The cause of that drop is not analysed here. The test
  `tests/fun/fun_upgrade_drive_asset_test.cpp` pins the speeds at 550 and 600.
- Not covered: other models, upgrade levels other than 0 and 3, slopes, and the press timing other than
  500 to 505. `docs/DEVIATIONS.md` gets no entry: no native difference was found.

## Test status

- `tests/fun/fun_rear_pair_asset_test.cpp`: the five new cases (EMP moving miss and hit, Swarmer, Disruptor, glue,
  cluster) pass on the canonical DAT (`fun-rear-pair-local-asset`).
- `tests/fun/fun_upgrade_drive_asset_test.cpp` (new, `fun-upgrade-drive-local-asset`): passes on the canonical DAT,
  including the Nitro (model 4) and Jumpjets (model 3) boosted speeds.
  Both targets are declared in `CMakeLists.txt` and skip cleanly (exit 77) without the DAT.

## Disclosures

- The glue validation compare on `mcr13-glue-m4-rear-b` re-ran `fun_pair_compare.py` and overwrote that run's
  `pair_compare.json` and `native_pair_replay.csv`. The result is equivalent (worst 1.2e-9), but the stored
  files are now the re-run output.
- The moving-glue launch (`mcr13-glue-moving-a`) ran at host load 3.18, above the gate of 3 used in earlier
  rounds. Its result matched; the capture is still usable, but the load is a caveat.

## Not done in this note

- Nitro and Jumpjets boost, against the Original, on models other than 3 and 4 or at upgrade levels other than 3 (scenario 5).
- Moving-target penetration of two moving cars, and glue or cluster contact on P0.
- A natural mine contact: the natural attempt (round 20) met P0 first and diverges at 628 (see above).
- Oil and glue contact with upgraded tires (GOAL section 11 item 3): not run. The purchase runner has no tire route for P1.
