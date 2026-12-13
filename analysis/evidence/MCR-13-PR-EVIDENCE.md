---
title: "MCR-13 PR evidence package (GOAL section 23)"
summary: "Gallery map for the combat and equipment Draft PR: each GOAL section 23 item to its original capture directories, comparison outputs, tests and numeric results, with reproduction commands, the parity summary, validation and storage. States which items have no original comparison. Not a faithfulness claim: no parity row is fully verified."
category: evidence
status: current
tags:
  - evidence
  - pr-handoff
  - combat
  - equipment
  - mcr-13
---

# MCR-13 PR evidence package

Branch `feat/combat-equipment-parity`, base commit `f1d6559`, with uncommitted
changes listed in section 1. Pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (verified
with `sha256sum` in this session).

**Claim boundary.** This package supports a Draft PR. It does not claim full
faithfulness. Every row in the [parity matrix](MCR-13-PARITY-MATRIX.md) is still
partial or divergent, and section 6 lists what is not captured.

Labels: **observed** = read from an original run; **prepared** = original run
from a prepared pose or injected state; **native** = native replay only;
**static** = pinned-executable reading; **inferred** = a reasoned step.

Paths under `analysis/raw/` are ignored local captures. `analysis/raw/qa-harness/<run>/`
is written by the QA runner and is not committed.

## 1. Implementation

- **Branch and commit.** `feat/combat-equipment-parity` at `f1d6559` (last commit:
  `feat(combat): opt-in race-loop car collision and scripted hosted shooters; ...`).
  Uncommitted at the time of this package:
  - new `include/mcr/simulation/vehicle_collision_extents.hpp` and
    `tests/simulation/vehicle_collision_extents_test.cpp` (ctest `vehicle-collision-extents`,
    asset-gated `vehicle-collision-extents-local-asset`);
  - `src/simulation/original_physics.cpp` (three functions beside the model bounds helpers);
  - `src/app/native_race_viewer.cpp` (opt-in `MCR_FUN_VEHICLE_COLLISIONS=1`);
  - `CMakeLists.txt` (two targets, two tests);
  - `analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md` (section "Static origin of the
    box extents and `+0xaa8`", open unknown 8 corrected) and `docs/DEVIATIONS.md` (D-30 row).
  - Other agent's uncommitted edits in the same tree (not part of this evidence and not
    reviewed here): `analysis/qa_harness/fun_pair_compare.py`, `fun_pair_replay.cpp`,
    `fun_prepared_pose_run.py`, `include/mcr/simulation/combat_scenario.hpp`,
    `src/simulation/combat_scenario.cpp`, `tests/fun/combat_vehicle_collision_test.cpp`,
    `tests/simulation/vehicle_collision_test.cpp`.
- **Draft PR URL.** None. No `gh` command was run in this session, and no PR is recorded in
  the repository. Open the Draft PR with the body in section 9.
- **Round 11 (uncommitted, 2026-12-08).** Terrain impact cues are emitted by the live drive loop and routed by the
  viewer (`simulation::route_cue_events`); the terrain keys are preloaded. Matrix rows were re-checked against the stored
  comparisons, and the GOAL section 22 checklist is in `MCR-13-PARITY-MATRIX.md` section 12. See
  [MCR-13-PR-DESCRIPTION.md](MCR-13-PR-DESCRIPTION.md) for the round-11 validation.
- **Reconstructed systems.** Front weapons 0-8 and cluster fragments; rear items 0-4; Ram-Booster
  flag and car-to-car routine; Active armor protection byte; Nitro; Jumpjets; motor, tire and
  armor arithmetic for 8 models and levels 0-5. Status per row: the parity matrix.
- **Architecture changes (this package).**
  - Car-to-car inputs are derived from the model rather than passed by hand. The box extents
    (`+0x800..+0x80c`) come from the DAT model payload through `FUN_00408110`'s arithmetic,
    and the `+0xaa8` slot (nominal speed, not mass) from the car's parameters. The two
    `FunCollisionInputs` fields keep their names.
  - The opt-in pass can now be enabled for the owner in the race viewer. Default sessions do not
    enable it.

## 2. Original evidence: gallery (GOAL section 23)

Every row names the original directory, the comparison output, the command or test, and the
numbers. `pair_compare.json` and `compare_summary.json` are read-only results from the runs.
The `max_abs_diff` in `pair_compare.json` covers the whole window, which starts at tick 498
for these runs; the one tick-498 breach (player 0 `y`, about 0.047) is the pre-placement window
artifact recorded in [MCR-13-PAIR-REPLAY-STEERING.md](MCR-13-PAIR-REPLAY-STEERING.md#comparison-results-pair-captures-native-replay-of-each-capture).

Comparison rule (`analysis/qa_harness/fun_pair_compare.py`): integer fields have tolerance 0,
double fields 1e-6 for `first_diff_tick`; the global tolerance is 2e-5.

| # | GOAL item | Original capture (`analysis/raw/qa-harness/`) | Native comparison output | Numeric result and event ticks | Original comparison? |
| ---: | --- | --- | --- | --- | --- |
| 1 | Plasma wall reflection vs slope collision | `mcr13-w42-plasma` (world 42 ramp), `mcr13-w42-plasma-face`, `mcr13-w42-plasma-try2`, `mcr13-w43-plasma` (world 43, side walls at x = -2.871 and -3.871) | `compare_summary.json` (`fun_proj_compare.py`) | Max error: w42 4.84e-8 (22 edge calls); w43 2.43e-7. Ground-follow removal at 525 (w42) and 537 (w43). Z held at 0.04 while the ground rose. Shot reached x = -2.889 at 536, 0.018 short of the wall, with no wall contact. | **Slope behavior: prepared, observed. Wall reflection on flat ground: observed (round 6).** `mcr13-t-w41-plasma-bounce-a` (world 41, ground 0, pose micro-units `-4158753,5352000,0,3356126,-977076,-212891`): five XY reflections at ticks 526, 618, 740, 849 and 959; native matches all 480 live ticks (max XY 5e-9, z 6e-12, immunity 0 mismatches). Reflection off a sloped face and a bounce into a second vehicle remain open. |
| 2 | Quantumtorpedo traversing a slope and reflecting | `mcr13-w42-quantum`, `mcr13-w42-quantum-face`, `mcr13-w43-quantum` | `compare_summary.json` | Max error: w42 1.34e-7 (597 edge and ground calls, alive to 1100); w43 4.82e-7. w42 reflections at 559, 627, 724, 830, 856, 882, 908, 997, 1064; w43 reflects off the x = -2.871 wall at 569 while climbing. Z = ground + 0.03 on the ramp. | Yes (prepared pose, one approach direction). Other headings not run. |
| 3 | Missile terrain following | `mcr13-w42-missile` | `compare_summary.json` | Max error 8.95e-8; 43 edge calls; edge expiry at 546; lifetime matches every tick. Z matches from tick 504 after the immunity-ordering fix (matrix section 5, D4 resolved). | Yes (prepared, world 42). World 43 not run. |
| 4 | Homing following a moving target | `mcr13-homing-m4-mov-a` (round 4, moving P1); also `mcr13-homing-p1mov-a` (P1 driven, no hit) and `mcr13-homing-m4-a` (parked P1) | `pair_compare.json` (`fun_pair_compare.py`) | `mov-a`: rows 402, max 4.99e-9, no field above 1e-6; hit at tick 537. `p1mov-a`: no hit; P1 vx 3.995e-6 at 504 and x 4.097e-6 at 537 (residual, unexplained). `m4-a`: hit at 536 (P1 60 to 20). | **Yes, one moving-target run.** Other layouts not run. |
| 5 | Disruptor passing through vehicles | `mcr13-disruptor-m3-a` (Pickup P0, parked Micro P1); `mcr13-three-disruptor-diag-b` (Pickup P0, parked Micro P1 and P2 on the aligned cells); terrain run `mcr13-w42-disruptor` (no vehicle) | `pair_compare.json` (both runs); `compare_summary.json` (w42 run) | `m3-a`: two projectiles hit P1 together at 529 (60 to 20), no change to 909; max 0.0468 at tick 498 (window artifact), all other fields within 1e-6. `diag-b` (round 9): P1 60 to 20 at 528, P2 60 to 20 at 548, P0 untouched; native three-car replay exact on 402 ticks per car. w42: max 8.76e-8; ground expiry 540, 541. | **Two parked vehicles (round 9, one launch).** Penetration of a moving vehicle: NOT captured. The three-driver launch reproduced in one of two tries (`mcr13-three-disruptor-a` timed out in the menus). |
| 6 | Machinegun sustained firing | `mcr13-t-mg-sustained-b` (purchased `weapon:2`, model 0, parked P1, front hold 500:1700); the first attempt `mcr13-t-mg-sustained-a` failed at launch (Wine exit 1) and is not evidence | `pair_compare.json` (`fun_pair_compare.py`, 1302 rows, ticks 499 to 1800); prepared one-round reference `compare_summary.json` (`mcr13-w42-mg`) | Ammo 10 to 0 at 504, 528, ..., 720 (24-tick cadence, nine gaps of 24). P1 60 to 54 at 510 and -6 at each 24-tick hit to 0 at 726 (ten hits, source 0). Native: P0 and P1 health, velocity, position and ammo identical; projectile slots max 4.8e-9. The first launch failure is not explained (the retry used the same purchase and keys, with three extra screenshot captures, and captured). | Yes (purchased, sustained fire, parked P1 killed by the tenth round). |
| 7 | Swarmer projectile spread | `mcr13-swarmer-m4-b` (original, parked P1); `mcr13-w42-swarmer`, `mcr13-w42-swarmer-face` (prepared) | `pair_compare.json` for `m4-c` (native after the D-29 fix); `compare_summary.json` for w42 | Original: two hits at 535 (60 to 20), four at 536 (20 to -60). `m4-c`: rows 403, max 0.047 at tick 498 (window artifact), no other field above 1e-6. w42: max 4.81e-7, 337 edge calls, edge expiries from 551. | Yes for hit timing on one parked target (D-29 fixed). Fire cue open (D-25). Moving target not run. |
| 8a | Rear item: standard mine | `mcr13-mine-m4-rear-b` (prepared P0 pose, scripted P1) | Native replay (notes only; see section 6) | Contact at 600, damage 30, deployer 0, consumed. Native matches P1 exactly over 500 to 640 (matrix row 2). | Yes (prepared, non-owner contact). |
| 8b | Rear item: oil | `mcr13-oil-m4-rear-a` | Native replay (notes only) | Recovery 180 from 601, no damage, object persists. | Yes (prepared, non-owner contact). |
| 8c | Rear item: glue | `mcr13-glue-m4-rear-b` | `pair_compare.json` | Glue flag set at 601; P1 speed 1.907 to 0 at 602. Rows 142, max 1.2e-9. | Yes (prepared, non-owner contact). Glue on a moving car not captured. |
| 8d | Rear item: EMP mine | `mcr13-emp-mine-m4-rear-a` | `pair_compare.json` | P1 60 to 50 at 600; EMP mask 8 and counter 360 on slot 3. Rows 142, max 6.84e-9. | Yes (purchased, non-owner contact). Shield-blocked EMP not captured. |
| 8e | Rear item: clustermine | `mcr13-cluster-m6-rear-a` (expiry); `mcr13-cluster-m6-frag-b` (fragment hit) | `pair_compare.json` (both) | Expiry: live from 504, freed at 612 with eight front shots; rows 202, max 7.74e-9. Fragment hit on parked P1: 60 to 40 at 739; rows 302, max 1.13e-8. | Yes (purchased expiry; fragment hit on a parked car). Fragment hit on a moving car not captured. |
| 9 | Ram-Booster collision | `mcr13-ram-buy-m4-a` (`--buy special:1`) and control `mcr13-ram-control-m4-a` (`--buy none`); also natural contact `fun-duel-contact-b` and prepared flag `fun-duel-contact-ram0` | `pair_compare.json` (ram-buy, ram-control); `collision_compare.json` (duel runs) | Flag `+0xb08` = 1 pre-call at 598 (purchased) and 0 (control). Contact 598: P1 60 to 29 (damage 31, impulse 3.0730) purchased vs 60 to 53 (damage 7, impulse 0.7243) control. Contact 654: P1 29 to 21 (purchased only). P0 damage 1 in both. Pair max 2.98e-8 in both. Duel: contacts at 468 and 497, damage 4/2 and 6/0. | **Yes, one purchased pair (two contacts).** Spark not compared. `c > 0` branch not exercised. |
| 10 | Active armor absorbing an appropriate hit | `mcr13-t-armor-missile-a` (prepared P1 Active armor at tick 499 through `FUN_PREPARE_ACTIVE_ARMOR=1`; P0 Missile purchase `weapon:3`, standoff pose, front presses at 504 and 624 with a second prepared round at tick 600). Purchased-state reference: `mcr13-special-armor-m2-a` | `pair_compare.json` (`special` block: health and protection per tick) | Missile 1 hits P1 at 531 and is absorbed: P1 `+0xb8c` 1 to 0, health stays 60, `+0xa0c` stays -1 and `+0xb0c` is not written (blocked-hit rule). Missile 2 lands at 651: health 60 to 20 (damage 40), source 0, `+0xa0c` 0, `+0xb0c` 40. `+0xb09` stays 1. Native: protection and health identical on 402 ticks; projectile slots max 4.7e-9. | Yes for the absorbed and the landing hit, with a **prepared** armor state on P1 (no P1 purchase route). |
| 11 | Nitro acceleration | `mcr12-nitro-prepared` (run `20261206T145849Z-1675683`, QA fixture with three charges) | recorded in `FUN-MODE-RULE-STATIC.md` (raw directory NOT in this checkout) | Twelve XY and planar samples within 1e-7 (four-dimensional distance) at ticks 504 to 702 (original tick = native tick + 102); charge and timer exact. Original power 5.0, acceleration 9.0, max health 60 at 504. | **Prepared, observed, bounded** (one car, model 0, level 1, flat track). Raw directory not verifiable here. |
| 12 | Jumpjet launch and landing | `mcr12-upgraded-moving` (purchased, run `20261206T192409Z-1945049`); `mcr12-jumpjet-prepared` (probe) | recorded in `FUN-MODE-RULE-STATIC.md` (raw directories NOT in this checkout) | Charge consumed at 504; vertical velocity 0.8799999952 at 504; sound 366. Samples 498 to 680 within 1.5e-6 per component (native tolerance 3e-6), including takeoff, descent, contact and landing. | **Purchased, observed, bounded** (flat ground). Slope activation not verified. Raw not verifiable here. |
| 13 | Motor, tire and armor upgrade effects | Twelve purchased runs `mcr13-upgrade-m0-111-control`, `-m0-222`, `-m0-333-gap4`, `-m0-555`, `-m0-235`, `-m2-523`, `-m1-412`, `-m3-143`, `-m5-324`, `-m7-531`, `-m4-241`, `-m6-413`; Time Trial `-tt-m3`, `-tt-m5` | Table in `MCR-13-UPGRADE-FORMULAS.md` (`upgrade_runtime_compare.py`); test `original-upgrade-formula` | At tick 504, six float fields bit-identical to native in every run (top speed `+0x848`, acceleration `+0x868`, max health `+0x904`, nominal speed `+0xaa8`, drag `+0x850`, roll `+0x858`). Extents `+0x800..+0x80c` identical across levels for each model. | **Yes, for the arithmetic at tick 504.** Driving consequences after 504 not measured. |
| 14 | Ammo Up replenishment | Prepared only: `mcr12-purchased-jumpjet-refill` (run `20261206T195602Z-1983091`, `FUN_PREPARE_REFILL=3`); Laser count 0 to 1 (run `20261203T135714Z-1487922`) | recorded in `FUN-MODE-RULE-STATIC.md` (raw directories NOT in this checkout) | Jumpjet charge 1 to 0 at 504, restored at 650 with sounds 366, 419, 423. Laser count 0 to 1, banner at 650, 656, 662, 674. | **Prepared contact only.** Natural pickup NOT verified. Conflicts with the matrix wording (section 6). |

Other original items in the matrix (no gallery requirement): front items 0-8 terrain runs in
`mcr13-w42-*` and `mcr13-w43-*` (section 3 of the matrix); Ram-Booster prepared flag runs;
EMP-Missile `mcr13-emp-m4-a` (P1 60 to 50 at 529, native replay identical on 403 ticks);
standard mine contact; Armor Up pickup (prepared only, no regression test).

### 2.1 Reproduction commands

Setup (no Wine):

```sh
cmake --preset dev && cmake --build --preset dev
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr13/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp \
    build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
```

Comparison of an existing capture (the scripts overwrite `pair_compare.json`, `compare_summary.json`
or `collision_compare.json` inside the run directory; copy the directory first to keep the raw copy):

```sh
# Two-car pair (Ram-Booster, EMP-Missile, Disruptor, Homing, Swarmer, rear items).
python3 -I analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-ram-buy-m4-a \
    --native-bin /tmp/mcr13/fun_pair_replay --model0 4 --weapon 6 --rounds 1 --model1 0 \
    --fire-tick 504 --hold-until 506 --end-tick 900
# Projectile (wave 42/43 prepared runs); the default --dat path is /mnt/asphalt, so pass the local DAT.
python3 -I analysis/qa_harness/fun_proj_compare.py analysis/raw/qa-harness/mcr13-w42-plasma \
    --native-bin <built fun_proj_native_replay> --dat extracted/asphalt-duell/datfile.dat
# Car-to-car routine (duel runs).
python3 analysis/qa_harness/collision_compare.py analysis/raw/qa-harness/fun-duel-contact-ram0 \
    --json analysis/raw/qa-harness/fun-duel-contact-ram0/collision_compare.json
# Purchased-upgrade snapshots.
python3 analysis/qa_harness/upgrade_runtime_compare.py mcr13-upgrade-m0-222
```

Asset-free and asset-gated checks in this package:

```sh
ctest --preset dev -R 'vehicle-collision-extents|fun-vehicle-collision-pass|vehicle-collision|fun-emp-missile-pair-local-asset' --output-on-failure
build/dev/mcr_vehicle_collision_extents_tests extracted/asphalt-duell/datfile.dat   # 104 of 104 bit-exact
```

Capture commands that need Wine or Xvfb were **not run** in this session (constraints). They are
recorded in `docs/QA-HARNESS.md`:
`analysis/qa_harness/fun_purchase_contact_run.py --name <run> --buy special:1 --model 4 ...` (Ram-Booster),
`--buy defense:N --rear-trace` (rear items), `analysis/qa_harness/fun_standoff_run.py --weapon N`
(standoff), `analysis/qa_harness/fun_upgrade_runtime.py --name <run> --model M --motor A --tires B --armor C`
(upgrades).

## 3. Parity matrix summary (copied from `MCR-13-PARITY-MATRIX.md`, not changed here)

| Area | Rows | Verified (bounded) | Partial | Divergent | Missing |
| --- | ---: | ---: | ---: | ---: | ---: |
| Front weapons 0-8 plus fragments (9) | 10 | 9 | 1 | 0 | 0 |
| Rear items 0-4 | 5 | 5 | 0 | 0 | 0 |
| Specials | 4 | 2 | 2 | 0 | 0 |
| Input (left, right, throttle, reverse and brake) | 4 | 3 | 1 | 0 | 0 |
| Upgrades (3 categories, 8 models, levels 0-5) | 3 | 3 (parameter values at tick 504 only) | 0 | 0 | 0 |
| Pickups | 2 | 0 | 2 | 0 | 0 |
| Damage paths | 6 | 2 | 3 | 0 | 1 |

Synced to `MCR-13-PARITY-MATRIX.md` round 11 (section 13 lists the changes). The matrix states that no
row is fully verified and that GOAL section 22 is not satisfied (its section 12 checklist gives each
bullet's status). The "verified (bounded)" rows are limited to the captured cases.

## 4. Validation (this session)

| Check | Command | Result |
| --- | --- | --- |
| Dev build | `cmake --build --preset dev` | pass (150 of 150) |
| New extents test, asset-free and asset-gated | `build/dev/mcr_vehicle_collision_extents_tests <DAT>` | pass; longitudinal worst error 1.49e-8 (asset-free); 104 of 104 model/variant pairs bit-exact |
| Dev ctest (display tests excluded) | `ctest --preset dev -E '^(native-renderer-smoke\|native-renderer-ghosting\|native-track-renderer-texture-smoke\|mcr06-canonical-appearance-validation)$'` | 100% of 101 passed; one skip (asset-gated); section 4.1 |
| Core build and ctest (same exclusions) | `cmake --build --preset core`; `ctest --preset core -E ...` | 100% of 98 executed passed; section 4.1 |
| Docs | `python3 analysis/scripts/check_docs.py` | passed |
| Preservation audit | `python3 analysis/scripts/mcr_preservation_audit.py` then `--check` | regenerated; `--check` passes |
| Whitespace | `git diff --check` | clean |

Display tests excluded (no Xvfb, no Wine): `native-renderer-smoke`, `native-renderer-ghosting`,
`native-track-renderer-texture-smoke`, `mcr06-canonical-appearance-validation`.

Asset-gated tests ran against the local canonical DAT (`extracted/asphalt-duell/datfile.dat`,
size 475009693 bytes), so `*-local-asset` tests are not skipped in this checkout. The
`native-race-projection-local-capture` test is skipped (asset-gated, needs a local raw capture).

Round 8 ran the 33-session frontend smoke (33 of 33 PASS) and six Original launches (five captured:
reverse and brake, world-47 crest; section 4.2). Not run: any race with the car-to-car pass enabled, the GUI viewer, and
the remaining canonical-asset differential captures.

### 4.1 Results

- **Dev ctest (final, current tree):** 100% of 101 tests passed, one skipped
  (`native-race-projection-local-capture`, asset-gated, needs a local raw capture), the four display
  tests excluded. Includes `vehicle-collision-extents`, `vehicle-collision-extents-local-asset`,
  `inventory-audit-check` and the `*-local-asset` tests against the local DAT. Log: 175.6 s.
- **Core ctest:** 100% of the 98 executed tests passed; `msd-local-asset` is disabled in this preset and
  `native-race-projection-local-capture` is skipped. The core run used the tree before the second audit
  regeneration; the core preset does not include `inventory-audit-check`.
- **check_docs.py:** passed.
- **Preservation audit:** `mcr_preservation_audit.py` regenerated; `--check` passes. The first regeneration
  was followed by a second one because another agent edited `docs/FUNCTION_MAP.md` and `docs/QA-HARNESS.md`
  in the same tree; the regenerated `analysis/inventory/*.json` reflect that current state.
- **First dev run (before regeneration):** 100 of 101 passed; the only failure was `inventory-audit-check`
  (stale generated artifact after the evidence edits), fixed by the regeneration above.
- **Whitespace:** `git diff --check` clean.

### 4.2 Round 8 (2026-12-08): reverse, brake and a world-47 crest

- **Frontend smoke, current tree:** `mcr-fun-frontend-smoke.py --mode all` under `xvfb-run`, 33 of 33 PASS,
  0 FAIL (`analysis/raw/fun-smoke-matrix/smoke-r8-tree.log`, ignored). Not a parity proof.
- **Reverse and brake, both drivers:** two captured pilots (`mcr13-rev-both-a`, `-b`) and one launch that
  never entered the race (`mcr13-rev-p0-rest-a`). Native `fun_pair_compare` matches planar position and
  velocity on both cars to 1e-15. Evidence: `MCR-13-PAIR-REPLAY-STEERING.md` (round 8). No native change.
  Replay tool: overlapping key spans now combine per tick (`fun_pair_replay.cpp`); the EMP and rear
  captures compare identically before and after.
- **World-47 crest and rising slope, three pilots:** `mcr13-t-w47-missile-crest-a`,
  `mcr13-t-w47-plasma-crest-a`, `mcr13-t-w47-missile-descend-a`. All three match `fun_proj_compare.py`
  over 602 ticks (max z 6e-8, immunity rows 0 mismatches). Evidence: `MCR-13-TERRAIN-COVERAGE.md` section 4.3.
- **Tests:** `combat-scenario` gained two embedded Original traces (reverse from rest, brake through zero),
  each at 1e-6 tolerance on the model 0 fixture.
- **Checks on this tree (final):** dev ctest 100% of 102 executed (`native-race-projection-local-capture`
  skipped, four display tests excluded); core ctest 100% of 99 executed (`msd-local-asset` disabled);
  `check_docs.py` passed; `mcr_preservation_audit.py` regenerated and `--check` current. The first dev run
  failed only `inventory-audit-check` (stale generated data after the evidence edits); fixed by regeneration.
- **Blockers:** pitched (downward or upward) shots cannot be staged (the prepared pose has no pitch);
  lateral banks not run (no pilot left); the world-40 bridge and overpass remain unreachable.

### 4.3 Round 9 (2026-12-08): three-car Disruptor, P1 armor and lateral terrain

Seven new Original launches (budget: path A 2 of 3, path B 2 of 3, path C 3 of 3; the lateral path's
third pilot was not run). Details, gates and blockers: `docs/QA-HARNESS.md` (round 9) and
`MCR-13-TERRAIN-COVERAGE.md` section 4.4.

- **Three-driver Fun route and three-car Disruptor (observed, native-compared):** `mcr13-three-disruptor-diag-b`
  reached the race with three local drivers. A Disruptor from P0 passes P1 (60 to 20 at 528) and then P2
  (60 to 20 at 548); P0 untouched. The native replay (`fun_pair_replay` with `FUN_PAIR_EXTRA_CARS`, compared with
  `fun_pair_compare.py --extra-models 0`) matches all three cars on 402 ticks each. Route and shim:
  `analysis/qa_harness/THREE-DRIVER-ROUTE.md`. One of two launches with the same clicks timed out in the
  menus (`mcr13-three-disruptor-a`, no race); cause not identified.
- **P1 garage Active armor (blocker):** the route for participant 1 (`--buy1 special:2`) did not register the
  purchase in three launches (`mcr13-armor-p1-missile-a`, `-diag-b`, `-prepared-c`): `+0xb09` stays 0 and the
  Missile hit lands at 531. The round-9 probable cause (no funds) is wrong: the garage showed 150200 for P1. The cause
  is the Micro, which has no Special slot (section 4.4).
- **Lateral bank and ramp (not matched):** `mcr13-t-w47-lateral-missile-a` (shot along the world-47 strip) first
  differs from native at tick 504 (y 8.0e-4) because the car sinks and pitches on the bank and the projectile
  replay holds the car static. `mcr13-t-w47-ramp-fire-a` is refused by the comparator (the car slides before the
  fire tick). A projectile-only replay cannot compare these; a car-motion replay is needed.
- **Tests and tools:** `fun_pair_replay` and `fun_pair_compare` regression on `mcr13-disruptor-m3-a` (two cars)
  unchanged (players identical, projectile max 4.9e-9). `CombatScenario` unchanged; the portable three-car test is
  unchanged. Dev ctest 100% of 98 executed (`native-race-projection-local-capture` skipped, the four display tests
  excluded); core ctest 100% of 95 executed (`msd-local-asset` disabled, the same skip).

### 4.4 Round 10 (2026-12-08): P1 garage Active armor and driver-2 steering

Four new Original launches (budget: path A 3 of 3, path B 1 of 3). Details, gates and blockers:
`docs/QA-HARNESS.md` (round 10) and `analysis/qa_harness/THREE-DRIVER-ROUTE.md` ("Driver 2 steering").

- **P1 garage Active armor (observed, native-compared):** `mcr13-p1-armor-m2-a` (participant 1 bought a
  Streetcruiser, model 2, then Active armor in the garage). `+0xb09` and `+0xb8c` are 1 from tick 480; the Missile
  from P0 hits P1 at 530 and is absorbed (`+0xb8c` 1 to 0, health 80); a second prepared Missile lands at 650
  (80 to 40). Native (`fun_pair_compare.py --model1 2 --levels 0,0,0`, participant 1's charge from `buy1 special:2`):
  health, protection, EMP words, position and velocity of P0 and P1 identical on 402 ticks; projectile slots within
  4.7e-9; P0 ammunition identical. The garage frame at 137 s (`picker-137s`, runtime-traces
  `followup/20261208T063542Z-422202`) shows 141000 credits, the item in a bottom slot and its description on the status line.
- **Cause of the round-9 failure:** the Micro (P1's default car) has no Special slot; the Active-armor cell reads
  `Not available for this car!`. The money was not the cause (150200 on P1's garage screen). Harness fix:
  `--model1 N` in `fun_purchase_contact_run.py` (participant 1's selector steps), with the route unchanged at 0.
- **Driver-2 steering (observed, native-compared):** `mcr13-p2-steer-a` (three drivers, no garage visit; P2 throttle,
  left steer, brake, reverse with left steer). Driver 2's position and planar velocity equal the native replay on
  207 ticks (largest difference 1.4e-8); drivers 0 and 1 unchanged. The native replay reads the driver-2 keys from the
  new `FUN_PAIR_EXTRA_KEYS` (probe-only).
- **Not captured:** the unarmored model-2 control of the same route (`mcr13-p1-control-m2-a` and `-b`; both timed out
  at the 420 s limit without a race). The absorb is attributed to the spent charge by the second hit in the same run.
  Driver 2's right steer and front and rear keys.
- **Launch reliability (blocker):** the route uses fixed-time clicks and the runner has no readiness check. Five
  launches failed without a race (`mcr13-three-disruptor-a`, `mcr13-rev-p0-rest-a`, `mcr13-emp-buy-c`,
  `mcr13-p1-control-m2-a`, `-b`). The executable's start (`file-access.log`) was late (+28.7 to +35 s) in three of the
  five and never in a captured launch, but two started early (+8.8 and +10.1 s). Cause not established.
- **Tests and tools:** `fun_pair_replay` regression on `mcr13-three-disruptor-diag-b` identical (players, special,
  projectiles 4.9e-9). No native source change in this round. The other session's uncommitted
  `fun_proj_compare.py` and `fun_proj_native_replay.cpp` edits were neither used nor changed.
- **Validation (this round):** `cmake --build --preset dev` and `core` pass. `ctest --preset dev` 100% of 100 executed
  and `ctest --preset core` 100% of 97 executed, both with `-E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`
  (`native-race-projection-local-capture` skipped; `msd-local-asset` disabled in core). `check_docs.py` passes;
  `mcr_preservation_audit.py` regenerated and `--check` passes.

## 5. Storage

- Root filesystem (`df -h .`): size 233G, used 174G, available 48G, 79% used.
- `analysis/raw` (ignored local captures): 2.6G in total (`du -sh`). Largest parts:
  `runtime-traces` 2.0G, `qa-harness` 234M (79 run directories), `wine-mcr03` 387M,
  `mcr13-combat` 3.1M, `fun-duel-diag-a-sheet.png` 984K, `fun-smoke-matrix` 12K.
- Files added by this package: one header, one test file, one evidence file (this document). No raw
  captures or large artifacts were created.

## 6. Items without an original comparison, and known inconsistencies

Not captured in an original run (open):

- Plasma reflection on a slope (the shot is removed before the wall on both worlds). Flat-ground multi-bounce is captured (round 6, world 41, five reflections; section 2 row 1).
- Active armor absorbing a hit: captured in round 7 with a prepared P1 armor state (`mcr13-t-armor-missile-a`), and in round 10 with a P1 garage purchase (`mcr13-p1-armor-m2-a`, section 4.4). The unarmored control of that route did not launch.
- Machinegun sustained fire: captured in round 7 (`mcr13-t-mg-sustained-b`). The first launch attempt (`-a`) failed with Wine exit 1; its cause is not determined.
- Disruptor passing through moving vehicles. It is captured through two parked cars (section 4.3); moving targets are not.
- Natural (non-prepared) pickups for Ammo Up.
- Glue on a moving car; EMP mine shield-blocked case; fragment hit on a moving car.
- Car-to-car pass enabled in a live race (the extents are now derived, but no original run exists
  with the pass on). Spark (`FUN_00443fc0`) not compared. The earlier overlap-displacement gap (D-31, `mcr13-cluster-m6-frag-a`: original 0.015218 vs native
  0.0076 per car) was a replay start-pose error, not a native bug; it is closed (see
  `MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md`, round 5).
- Terrain impact audio (keys 382, 397, 400 and 409 through the live loop) is not observed. The keys
  are routed by `terrain_impact_sound_for_expiry` (round 11); no run has played them.
- Fire keys 379 (Swarmer and EMP-Missile, static table proof), 383, 395, 401 and 405 are wired; their
  audible playback is not observed (D-25). The earlier "fire cue missing" wording is superseded.

Raw items whose comparison output or raw directory is not in this checkout (reported from notes):

- `mcr13-mine-m4-rear-b` and `mcr13-oil-m4-rear-a` have no `pair_compare.json` here; their native
  numbers are from `MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md` and the matrix.
- Nitro, Jumpjet, Ammo Up runs (`mcr12-*`) are not in `analysis/raw/qa-harness`.

Inconsistencies found while building this package (not edited, except where noted):

- `MCR-13-TERRAIN-SLOPE-MATRIX.md` (top table, the rows with "Z mismatch at 511 (D4)") is superseded by
  its later section ("D4 ... agree with the original") and by the current `compare_summary.json`
  values. Those rows should be regenerated.
- `MCR-13-PARITY-MATRIX.md` section 5 (Pickups, Ammo Up) says "natural pickup in one world-41 run". The
  notes (`FUN-MODE-RULE-STATIC.md`, `HANDOFF.md`) describe prepared contacts.
- Round 10 matrix row 7 (Quantumtorpedo) said "divergent (D-32 open)" while section 10 said D-32 was
  resolved. The stored bank run (`mcr13-t-w43-quantum-bank`, owner immunity exact on 597 ticks) and
  `DEVIATIONS.md` D-32 (fixed) agree with the resolved reading; round 11 sets the row to verified (bounded).
- Round 10 matrix rows for Nitro and Jumpjets said verified (bounded) while their raw runs are not in
  this checkout. Round 11 sets them to partial for that reason.
- `MCR-13-PARITY-MATRIX.md` and `MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md` say the owner's extents
  and mass have no native source. Section 1 supersedes that for the owner (D-30 updated).
- The name `mass` for `+0xaa8` is wrong (it is the nominal speed). The API name is kept.
- Several pair comparisons show `max_abs_diff` about 0.047 at tick 498. That is the pre-placement
  window (`MCR-13-PAIR-REPLAY-STEERING.md`), not a result for the window 499 to 640.

## 7. Reconstructed behavior not verified (summary for reviewers)

- No row is fully verified. Partial rows (for example, Homing and Swarmer target layouts,
  terrain beyond worlds 42 and 43, upgrade dynamics beyond tick 504) are the open GOAL section 22 items.
- Hosted cars in native fixtures are native-only; they are not Original evidence.
- The opt-in car-to-car pass is off by default and not enabled by any test that runs the live
  drive loop (the drive loop has no headless execution).

## 8. Open questions for the owner

1. Accept the nominal-speed interpretation of `+0xaa8` as the pass input, and rename the
   `FunCollisionInputs::mass` field in a follow-up (the field is owned by the collision-pass change).
2. Capture a live Fun race with `MCR_FUN_VEHICLE_COLLISIONS=1` and compare the owner's contacts with the original.
3. Decide whether the Disruptor pass-through and the MG sustained-fire captures are in scope for this PR.

## 9. Ready-to-paste PR description (Draft, round 10)

Superseded by [MCR-13-PR-DESCRIPTION.md](MCR-13-PR-DESCRIPTION.md) (round 11), which also covers the
terrain cue wiring and the GOAL section 22 checklist. The text below is kept for the round-10 record.

Title (Conventional Commits): `feat(combat): MCR-13 combat and equipment parity evidence package`

```markdown
## Summary
Draft PR for MCR-13 combat and equipment parity (`feat/combat-equipment-parity`). Not fully faithful: every parity row is partial or divergent (see `analysis/evidence/MCR-13-PARITY-MATRIX.md`).

## What this adds
- Car-to-car collision inputs derived from the model: box extents (+0x800..+0x80c) from the DAT payload, and the +0xaa8 nominal speed from the purchased levels (`include/mcr/simulation/vehicle_collision_extents.hpp`). Bit-exact with the captured original for 8 models and 13 variants (asset-gated test).
- Opt-in race-viewer switch `MCR_FUN_VEHICLE_COLLISIONS=1` for the Fun car-to-car pass. Default sessions unchanged.
- Evidence package: `analysis/evidence/MCR-13-PR-EVIDENCE.md` (gallery map with numbers, reproduction commands, storage).

## Original evidence
- Prepared-pose projectile captures (worlds 42/43) match native within 4.8e-7 (MG, Laser, Disruptor, Plasma, Quantumtorpedo, Missile, Swarmer, Homing, cluster fragments).
- Purchased two-car contacts: Ram-Booster (P1 60 to 29, damage 31 vs 7 without), Disruptor and Swarmer hits on a parked car, EMP-Missile, Homing, and rear items (mine, oil, glue, EMP mine, cluster) under prepared poses.
- Purchased upgrades: six float fields bit-identical at tick 504 across 8 models.
- Purchased Active armor for participant 1 (garage, model 2): one Missile absorbed and the charge spent, the next hit lands; native exact on 402 ticks (round 10).
- Driver-2 steering with throttle, left steer, brake and reverse in a three-driver Fun race: native exact on 207 ticks (round 10).

## Not captured (open)
Plasma reflection on a slope, the unarmored control for the P1 Active-armor purchase (launch failures), Disruptor through moving vehicles, natural Ammo Up pickup, live race with the car-to-car pass enabled, driver-2 right steer and front or rear keys. Details in section 6 and section 4.4.

## Validation
- `cmake --build --preset dev` and `core`; `ctest` for both presets with the four display tests excluded (results in section 4.1).
- `check_docs.py`, `mcr_preservation_audit.py` (regenerated and `--check`).
- Not run: Wine, Xvfb, GUI viewer, the 33-session smoke matrix.

🤖 Generated with [Claude Code](https://claude.com/claude-code)
```

## Round 11 addendum (evidence for the PR, 2026-12-08)

- **New tooling:** readiness-gated clicks (`run-mcr03-wine.sh --click-gated`, `mcr03-gate-wait.py`, `fun_gate_refs.py`,
  `fun_purchase_contact_run.py --gate-refs`). The fixed-time path is unchanged. Unit test: `tests/test_fun_upgrade_runtime.py`.
- **Runs (new, ignored raw):** `mcr13-r11-calib-armor-a`, `mcr13-r11-gated-armor-a`, `mcr13-r11-p1-control-gated-a`,
  `mcr13-r11-p2-missile-a`, `mcr13-r11-p2-glue-rear-b` (no drop, Micro has no Glue slot), `mcr13-r11-p2-oil-rear-c`.
  Six pilots: 3 on the armor path, 3 on the driver-2 path, none on world 40.
- **Results:** gated armor run equal to the round-10 capture on every tick; P1 unarmored control takes the Missile at 530
  (native exact); driver-2 right steer, front and rear items observed (native exact on driver-2 motion; driver-2 shot and
  rear object not modelled natively). World 40 unreachable.
- **Validation:** 33 of 33 frontend smoke sessions PASS on `build/dev` (SHA-256 `f52fcbe7…`); dev and core ctest pass
  (display-backed tests excluded). The smoke matrix is not a parity proof.
- **Not run:** world 40 (no route), four local drivers in Fun, pitched or sloped shot comparisons.

## Round 12 addendum (evidence for the PR, 2026-12-08)

- **Runs (new, ignored raw; no commits of captures):** `mcr13-plasma-veh-a` (Path A, gated), `mcr13-moving-contact-b`
  (Path B, gated), `mcr13-upgrade-drive-m0-m3b` (Path D, fixed time). One launch failed before a manifest
  (`mcr13-upgrade-drive-m0-m3`, menu stall, runner timeout; its run directory was removed before the retry).
  Pilot budget: A 1 of 3, B 1 of 3, C 0 (the type-2 hazard route was not found), D 2 of 3.
- **Results:** Plasma hits parked P1 (60 to 30 at tick 517), native exact. Head-on moving contact: both cars 60 to 53 at
  569, native exact with the car-to-car step (and not without it). Purchased engine level 3, 1100 ticks of throttle:
  native exact (position within 1.6e-6); level 0 diverges from tick 504. Course-edge contacts at speed: health 60 to 52
  at 631 and 52 to 50 at 662, native exact.
- **Tooling:** `fun_drive_compare.py` (new), `--p0-key` for the upgrade runner, `--world` for the duel and purchase runners
  (default 41 unchanged). No native source change.
- **Not claimed:** a moving or second Plasma target; Plasma attribution beyond the one shot; the `c > 0` restitution and the
  spark; a live Fun race with the car-to-car pass enabled; tire and armor driving, steering and braking; the type-2 hazard
  on world 46 (planner: no route found); world 40.
- **Validation:** dev ctest 100 of 100 and core ctest 97 of 97 (display-backed tests excluded); `check_docs.py` passes;
  `mcr_preservation_audit.py --check` passes; smoke matrix 33 of 33 PASS on `build/dev` (SHA-256 `8737246b…`). Details in
  [QA-HARNESS round 12](../../docs/QA-HARNESS.md#validation-round-12).

## Round 13 addendum: hazard, car contact, upgrade driving and moving Plasma (2026-12-08)

- **Type-2 hazard (world 46):** observed with a prepared pose, three pilots (one pass-over with the audio trace, one parked
  cadence). Health and cooldown match the native replay; the Original's hazard sound request is id -1 (no key).
- **Car-to-car:** two unequal-model contacts (both orders) and one non-contact sideswipe. Native exact with the car-to-car
  step. The `c > 0` branch is not reached.
- **Upgrade driving:** the readiness gate now covers the upgrade route. The engine-3 gated re-run is byte-identical to the
  round-12 capture (18 of 18 gates matched). Tire 3 and armor 3 driving is native exact over 680 ticks.
- **Plasma:** a second vehicle hit (P1 driving from tick 500), native exact.
- **Validation:** dev ctest 100 of 100 and core ctest 97 of 97 (display-backed tests excluded); `tests/test_fun_upgrade_runtime.py`
  13 of 13; smoke matrix 33 of 33 PASS on `build/dev` (SHA-256 `bdbd7e05…06bb`). Details in
  [QA-HARNESS round 13](../../docs/QA-HARNESS.md#hazard-two-driver-upgrade-drive-and-moving-plasma-pilots-round-13-mcr-13-2026-12-08).
- **Open:** `c > 0`, a live Fun race with the car-to-car pass, a fast moving target, braking from a steady speed, and
  the tire and armor garage references (built, not validated by a gated run).

## Round 15 addendum: specials, EMP deferral, fast Plasma and separating contact (2026-12-08)

- **Native change (EMP deferral):** `FunRearActionSampler::step` takes the car's EMP state. While EMP is active the edge is
  not consumed and the previous state is not updated, so a press latched during EMP fires at the first tick after the clear.
  Five call sites pass the EMP state. Asset-free tests in `mcr_fun_mode_session_tests` cover the cases. Native behaviour
  changes only for a press held or latched during EMP.
- **Tooling:** `fun_drive_compare.py` now reads the live charge (+0x978) instead of the raw garage level (+0x974), and uses the
  run's model; `fun_collision_sign.py` classifies overlap calls that change no body; `fun_purchase_contact_run.py` accepts the
  0x100 extra bit on `--p0-key` (P0 only; P1 stays at 0xFF).
- **Observed (headless, isolated Wine):** Jumpjets SPACE (model 0), Nitro SPACE (model 7), Plasma at a fast P1, a rear-end
  contact at setup (c = 0), and the EMP-latched Nitro press (Original timing). Details, tolerances and limits are in
  [MCR-13-PARITY-MATRIX round 15 addendum](MCR-13-PARITY-MATRIX.md) and [MCR-13-SPECIAL-ACTIVATION section 9](MCR-13-SPECIAL-ACTIVATION.md).
- **Open:** `c > 0`, a live Fun race with the car-to-car pass, braking from a steady speed, Nitro and Jumpjets on other
  models and levels, and the native end-to-end EMP case with a P1 shooter.
