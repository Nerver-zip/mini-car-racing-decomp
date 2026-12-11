---
title: "MCR-13 moving-target pilots: EMP-Missile, Swarmer and Disruptor against a driven second car"
summary: "Original (headless Wine, one capture per scenario) and native replays of front weapons fired at a second car that drives across the line of fire. EMP-Missile hits the moving P1 at tick 541 with the EMP flag, Swarmer hits it three times (536-538, kill), and a Disruptor hit at 536 is one penetration. Each native replay matches health, EMP state, positions and velocities exactly and projectile fields within 4.9e-7. The pre-screen step used the native replay only; each capture is a single run. The engine-level-3 drive on models 3 and 4 matches the Original over 900 ticks; the Nitro and Jumpjets boost is not verified because the Original's special purchase did not register."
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

## Results

| Run (raw, ignored) | Weapon, ID, model | P0 key span | Original P1 health | Native P1 health | Ticks compared | Max error | First mismatch |
| --- | --- | --- | --- | --- | ---: | --- | --- |
| `mcr13-emp-moving-a` | EMP-Missile 6, model 4 | `500:506:0x40` | 60 to 60 (no hit) | 60 (no hit) | 402 | pos 0.0, projectile 4.9e-9 | none (miss at 504 fire) |
| `mcr13-emp-moving-b` | EMP-Missile 6, model 4 | `516:518:0x40` | 60 to 50 at 541 | 60 to 50 at 541 | 391 | pos 0.0, vel 1.1e-16, projectile 4.9e-9 | none |
| `mcr13-swarmer-moving-a` | Swarmer 5, model 4 | `500:506:0x40` | 60, 40 at 536, 20 at 537, 0 at 538 | same | 402 | pos 2.2e-16, vel 3.3e-16, projectile 2.4e-7 | none |
| `mcr13-disruptor-moving-a` | Disruptor 8, model 3 | `510:512:0x40` | 60 to 40 at 536 (one hit) | same | 397 | pos 0, vel 3.7e-21, projectile 4.9e-9 | none |
| `mcr13-glue-moving-a` | defense:3 glue, P0 model 4, P1 model 0 driving up | P0 drop `500:506:0x85` | glue flag at 542, P1 speed 1.43 to 0.04 at 543 | same | 142 | pos 9e-10 (P0), 0 (P1), vel 3e-21 | none |
| `mcr13-cluster-moving-a` | defense:5 cluster, P0 model 6, P1 model 0 driving up `640:680` | P0 drop `500:506:0x85` | 60 to 40 at 668 (speed 1.06), 40 to 20 at 687 | same | 302 | pos 1.1e-8 (P0), 0 (P1), projectile 5e-9 | none |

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

## Scenario 5: engine level 3 drive, Nitro and Jumpjets (partial, not verified)

Captured with `analysis/qa_harness/fun_upgrade_runtime.py` (headless runner, gate refs
`mcr13-r13-upg-refs-m3`, 4 s garage gap, 900 ticks, throttle 500 to 900). Both capture configs
lack `FUN_EXTRA_TRACE=1` and `FUN_EXTRA_DIK=0x39`, which the earlier working special runs set
(for example `mcr13-r15-jump-space-a`). The extra key in the QA mask was therefore most likely
never delivered to the Original (inferred), and no extra state was traced. Whether the garage
purchase itself registered is unknown: a missing `fun_extra.bin` and a zero `observed_special`
(which records only Ram-Booster and Active armor) do not show it.

| Run (raw, ignored) | Model, engine | Original (observed) | Native replay | Ticks | Max error | First mismatch |
| --- | --- | --- | --- | ---: | --- | --- |
| `mcr13-nitro-m4-e3-a` | Van (4), engine 3 | speed 1.727 at 550, 2.599 at 600; health 92 at 636, 90 at 681 | extra key removed | 900 | x 0, y 0, vx 1e-6, vy 0, health 0 | none |
| `mcr13-nitro-m4-e3-a` | same | same | Nitro key pressed (`0x100` at 500:506, as captured) | 900 | x 0.633, y 0.673, vx 2.17, vy 1.65, health 10 | y at 505 |
| `mcr13-jump-m3-e3-a` | Pickup (3), engine 3 | speed 1.830 at 550, 2.545 at 600; health 92 at 635, 89 at 676 | extra key removed | 900 | x 4.7e-7, y 2.4e-7, vx 6e-7, vy 4.2e-7, health 0 | none |
| `mcr13-jump-m3-e3-a` | same | same | Jumpjets key pressed (`0x100`) | 900 | x 0.966, y 1.842, vx 1.695, vy 2.484, health 11 | y at 506 (z at 505) |

- **Engine level 3 (observed, native-exact):** on model 4 and model 3 the drive without any extra key matches
  the Original over all 900 ticks (worst 1e-6). Model 4 is pinned by `tests/fun_upgrade_drive_asset_test.cpp`
  (speed and y at 550 and 600, health at 600 and 690). Model 3 is evidence only; it has no pinned test.
- **Nitro and Jumpjets (not verified):** the divergence in the table comes from the replay, not the engine.
  `fun_drive_compare.py` derives the extra from the manifest's requested special cell, even with
  `--extra-id -1`, so it presses an extra the Original's motion shows no sign of. Removing the extra key
  makes both runs exact. This is a capture-configuration error, not a native difference, so
  `docs/DEVIATIONS.md` gets no entry. The stored round-15 Nitro run (`mcr13-r15-nitro-space-b`, model 7,
  levels 0,0,0) replays exactly with the extra on and off, so it does not isolate the boost and adds no
  Nitro evidence. A Nitro or Jumpjets check needs a capture with both config lines and a confirmed press.

## Test status

- `tests/fun_rear_pair_asset_test.cpp`: the five new cases (EMP moving miss and hit, Swarmer, Disruptor, glue,
  cluster) pass on the canonical DAT (`fun-rear-pair-local-asset`).
- `tests/fun_upgrade_drive_asset_test.cpp` (new, `fun-upgrade-drive-local-asset`): passes on the canonical DAT.
  Both targets are declared in `CMakeLists.txt` and skip cleanly (exit 77) without the DAT.

## Disclosures

- The glue validation compare on `mcr13-glue-m4-rear-b` re-ran `fun_pair_compare.py` and overwrote that run's
  `pair_compare.json` and `native_pair_replay.csv`. The result is equivalent (worst 1.2e-9), but the stored
  files are now the re-run output.
- The moving-glue launch (`mcr13-glue-moving-a`) ran at host load 3.18, above the gate of 3 used in earlier
  rounds. Its result matched; the capture is still usable, but the load is a caveat.

## Not done in this note

- Nitro and Jumpjets boost, against the Original, on any model at an upgrade level above 0 (scenario 5).
- Moving-target penetration of two moving cars, and glue or cluster contact on P0.
