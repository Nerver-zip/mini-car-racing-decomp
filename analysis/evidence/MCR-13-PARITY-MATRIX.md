---
title: "MCR-13 parity matrix (GOAL section 18 dimensions, status per row)"
summary: "Decision-ready coverage matrix for the combat and equipment milestone: every front weapon, cluster fragment, rear item, special, upgrade category, input path, pickup and damage path, each with its original source of truth, native file, regression tests, evidence class, status and remaining blockers. Round 11 re-checked every stored original comparison against the verified definition, upgraded the rows that qualify, and adds the GOAL section 22 checklist with the status of each acceptance bullet."
category: evidence
status: current
tags:
  - evidence
  - combat
  - equipment
  - parity
  - mcr-13
---

# MCR-13 parity matrix

[MCR-14](MCR-14-CPU.md) adds bounded Versus observations for front ID 2,
including a normalized direction regression, impact, damage and respawn.
The [high-budget pair](MCR-14-CPU.md#expanded-parity-matrix) adds two
rear deployments and a pickup-slot reuse check, including object lifetime.
These leave the historical Fun-mode classifications and open gates intact.

Pinned `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The historical matrix covers work through R229. The readiness addendum uses fresh original runs. [The damage replays](MCR-13-DAMAGE-HANDLING-EFFECTS.md)
cover two R13 hazards, the respawn control, R20, R219, R225, R226, R227 and R228. Section 12 is
the current acceptance checklist. Round-specific addenda record the evidence
available at the time.

## Opponent readiness windows

This addendum covers the required windows in the [readiness plan](../../docs/QA-OPPONENT-READINESS.md).
See [shared-state evidence](QA-STATE-ORACLE.md#shared-state-and-equipment).
Use the case names with `--case` in the [suite](../../docs/QA-HARNESS.md#run-a-comparison-suite).
The grid cases use only initial configuration and input. Grid ranges
include setup at −2 and −1. All tick bounds are inclusive. A departure
denotes the first post-pass snapshot without the item. An empty press
denotes a new sampled request at zero charges.

| Row and cases | Drivers | Class and range | Required observation and control |
| --- | --- | --- | --- |
| N1 `n1`, `n1-control` | 2 | Grid −2…640 | Moving P1, contact at 584 and subsequent barrier interaction. Stationary P1 control without damage. |
| N2 `n2-p0`, `n2-p1`, `n2-both` | 2 | Grid −2…640 | Garage purchases with swapped deployment ticks 504 and 510, both at 504, moving contact. |
| N2/E3 `n2-recovery` | 2 | Grid −2…850 | Destruction at 648, credit, inactivity, first active step at 768. |
| N3/E1/E4 `n3-busy` | 3 | Grid −2…640 | Two ID 5 owners at 504, 12 active, all gone by 624. Global compaction order. |
| N3/E1 `n3-persistent` | 3 | Grid −2…720 | IDs 1 and 8 at 576 and 594. Departures 606 and 657. P1 hits both other drivers, mask 5. |
| N3/E1 `n3-retarget` | 3 | Grid −2…720 | IDs 1 and 4 at 606. Guided target P2 to P0 at 613. Departures 649 and 620. |
| N3 `mcr_combat_scenario_tests` | 8 | Synthetic | 48 concurrent launches ordered by owner. Capacity control only. |
| N4 `n3-busy`, `n4-full`, `n4-armor` | 3, 3, 2 | Grid −2…640 | Ammo Up at 630 with empty and full inventory. Armor Up at 608. Each replaces one slot. |
| N4 `n4-keep`, `repeat-n4-keep` | 1 | Two grids −2…3506 and −2…1100 | Natural possession at 739, ten points, finish and same-track restart from results without a reseed. Independent strict repeat. |
| N4 `mcr_fun_mode_session_tests`, `mcr_fun_objective_candidates_tests` | 1 | Synthetic | Separate native reset, clean timers and first seed retained. |
| E1 `e1-trio` | 3 | Grid −2…850 | ID 0 ten-shot cadence, IDs 2 and 3 activate at 504, empty press at 564. Slope crossing, departures 796, 657 and 718. |
| E1 `e1-pair` | 2 | Grid −2…1250 | IDs 6 and 7 activate at 504, empty press at 564, departures 570 and 1224. |
| E1 `e1-layer` | 2 | Prepared 499…1020 | ID 2 crosses from layer 1 to 0 at 607 and departs at 984. Compare selected edges and triangles. |
| E1 `e1-rear` | 3 | Grid −2…860 | Rear IDs 1, 2 and 3 deploy at 504 with empty presses at 570. Check oil and glue draws. |
| E1 `e1-jump` | 2 | Grid −2…720 | Jumpjets and rear ID 0 at 504. Empty presses at 534 and 570. Landing at 574. |
| E1 `e1-nitro` | 2 | Grid −2…720 | Nitro at 504, empty press at 534, counter runs from 168 to 0 by 672. |
| E1/E4 `e1-fragments` | 2 | Grid −2…1360 | Rear ID 4 at 504, empty press at 564, eight ID 9 fragments at 612, damage and final departure. |
| E1 `r226`, `armor-control` | 2 | Prepared 499…700 and 499…900 | Active Armor charge loss at 529 and refill at 650. Unprotected hit control. |
| E1 `moving-ram`, `moving-ram-control` | 2 | Grid −2…640 | Purchased Ram-Booster and unmodified control at 584, P1 health 36 and 55 respectively. |
| E2 `e2` | 1 | Isolated 1,728 trials | Eight models × all 216 level tuples, including baseline and extremes. |
| E3 `e3-branches` | 2 | Isolated 60 trials | Adjacent attribution, hazard, shield and signed health branches. |
| E3 `r13-parked`, `r13-moving`, `r20` | 2 | Prepared 499…560, 499…700 and 560…700 | Hazard timing, moving damage and subsequent pickup. |
| E3/E4 `r225`, `r227`, `r228` | 2 | Prepared 499…780 and 499…800 | Cluster contact, penalty and reactivation including the full R225 tail. |
| E4 `e4-pool` | Allocator | Isolated 19 requests | Mixed bucket order, allocation, eviction and refusal at the 600-slot boundary. |

The three-driver prepared `r219` window at 499…700 remains a diagnostic.
These rows cover specific loads, actions and control conditions. Natural
saturation, additional terrain combinations and player-to-player flag
theft remain open. Broader MCR-13 criteria below retain their own scope.

## Method and limits

- **Evidence base.** Stored Original captures under `analysis/raw/qa-harness/`,
  native comparison reports, pinned C++ regressions and static instruction checks.
  Earlier reports with an unlabeled score field or incomplete owner coverage
  are superseded by the nine-run comparison for the cases above.
- **Upgrade rule (round 11).** A row is `verified (bounded)` only when all three hold:
  (a) a stored original comparison exists in this checkout, with a stated tolerance
  (`compare_summary.json` uses 2e-5 on positions and velocities; `pair_compare.json`
  reports the max absolute difference per field and the first mismatch tick); (b) a native
  test or native replay of the same inputs is pinned; (c) the scope is named in the row.
  A row whose only evidence is a note whose raw run is absent from this checkout stays
  `partial`, because it cannot be re-checked here.
- **Not in this checkout.** The `mcr12-*` runs (natural Ammo Up, purchased and prepared
  Nitro, purchased Jumpjet) have no raw output under `analysis/raw/`; their rows are
  `partial` for this reason. `mcr13-mine-buy-b` has `right_steer_native.csv` and the embedded
  Original trace in `combat-scenario`, but no `pair_compare.json`. `mcr13-standoff-emp-d` and
  `mcr13-t-w43-missile-bound` have no `pair_compare.json` (the latter has `compare_summary.json`).
- **Hosted fixtures** (`FunExtraFrontHost`) are native-only. They drive the production
  damage code with scripted levels. They give controlled multi-vehicle combat, but they
  are not Original evidence and close no Original-parity item.
- **Test names** were checked against the `add_test` entries in `CMakeLists.txt` and
  the test sources.

### Evidence classes

| Class | Meaning |
| --- | --- |
| direct observation | Recorded from a running Original (trace, capture or natural run). |
| prepared experiment | Original run from a prepared pose or injected state (QA harness). |
| static | Read from the pinned executable (disassembly, tables). No run. |
| inference | Concluded from other evidence; not checked directly. |
| native-only | Only the native implementation and its tests; no Original counterpart. |

### Status values

- **verified (bounded)**: matches the Original for the cases checked, with a stored
  original comparison and a stated tolerance, and a pinned native test or replay. The
  suffix names the captured, prepared or cadence cases; anything outside them is open.
- **partial**: some behavior matches; a stated part is unverified or open.
- **inferred**: behavior is taken from static reading or a single case.
- **missing**: no evidence for the behavior, or no implementation for it.
- **divergent**: a known native difference from the Original that is measured and open.

## Summary

| Area | Rows | Verified (bounded) | Partial | Divergent | Missing |
| --- | ---: | ---: | ---: | ---: | ---: |
| Front weapons 0-8 plus fragments (9) | 10 | 9 | 1 | 0 | 0 |
| Rear items 0-4 | 5 | 5 | 0 | 0 | 0 |
| Specials | 4 | 4 | 0 | 0 | 0 |
| Input (left, right, throttle, reverse and brake) | 4 | 4 | 0 | 0 | 0 |
| Upgrades (3 categories, 8 models, levels 0-5) | 3 | 3 (parameters and sampled driving) | 0 | 0 | 0 |
| Pickups | 3 | 3 | 0 | 0 | 0 |
| Damage paths | 6 | 4 | 1 | 0 | 1 |

The totals count the individual rows in sections 1–6. A bounded comparison
covers the named encounters. Section 12 lists the remaining conditions for
acceptance, including interactions across these rows.

## 1. Front weapons (`FunFrontProjectileWorld`, IDs 0-8) and cluster fragments (ID 9)

Native: `include/mcr/simulation/fun_front_projectile_world.hpp`,
`include/mcr/simulation/fun_projectile.hpp`, owner attribution in
`include/mcr/simulation/fun_combat_attribution.hpp`.

| ID | Weapon | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard MG | `FUN_00411390`, `FUN_00411b40`, `FUN_004117c0` (24-tick cadence, table row) | 24-tick cadence; 6 damage per hit; 10 rounds per level; non-following terrain flight and ground contact | `combat-scenario`, `fun-participant-combat`, `fun-session-lifecycle`; world-42 comparison `mcr13-w42-mg` (`analysis/qa_harness/fun_proj_compare.py`, worst 4.9e-8) | direct observation (sustained purchased fire: `mcr13-t-mg-sustained-b`, ten rounds at 24-tick spacing, native exact over 1302 rows) + prepared (world 42 ramp shot) + static (cadence) | verified (bounded: world 42 prepared shot; world 41 sustained two-car fire; cadence and ammunition exact) | World 43 near-boundary flight was sampled. Moving-target and multi-target hits remain open. Vehicle and terrain impact variants are selected using the separate cosmetic RNG; six seeded vehicle-impact requests match the original ([round 47](MCR-13-COMBAT-PRESENTATION.md#round-47-machine-gun-impact-variants-and-shared-draws)). One seeded machine-gun edge expiry matches original key 388 ([round 48](MCR-13-COMBAT-PRESENTATION.md#round-48-machine-gun-boundary-impact-variant)); other variants and RNG callers remain incomplete. One low-health call-site trace and seeded ten-impact replay match ([round 50](MCR-13-COMBAT-PRESENTATION.md#round-50-low-health-cosmetic-rng-call-trace)).; one prepared airborne boundary crossing and subsequent ground expiry match the native replay ([round 53](MCR-13-TERRAIN-COVERAGE.md#round-53-airborne-machine-gun-boundary-and-ground-expiry)). Visual: the native viewer draws the subtype-3 line with the tracer module (`draw_original_tracer_line`) instead of the 3-by-3 marker. Pixel parity is observed for four captured Original calls at ticks 505 and 530 (45 changed pixels each, zero mismatches over the full 640x220 raster; [LASER evidence, pass V5](MCR-13-LASER-PRESENTATION.md#pass-v5-captured-line-pixels-endpoint-order-and-the-native-tracer-machine-gun)). Frame-level parity is not measured (the Original capture is two-driver, the native smoke is single-driver), and the visibility gate and layers other than 0 are not exercised, so no frame-level visual parity is claimed. |
| 1 | Homing | `FUN_00411b40` target scan (static) | Steers to the nearest active participant ahead. The scan is indices 0-7 in ascending order, owner excluded | `fun-mode-session`, `fun-projectile-owner`; two-car replay `analysis/qa_harness/fun_pair_compare.py` (not a ctest) | prepared experiment (`mcr13-w42-homing-probe` 7.4e-8, `mcr13-w42-homing-target` 6.7e-8, `mcr13-w42-homing2` 7.4e-8) + direct observation (moving P1 hit at tick 537, `mcr13-homing-m4-mov-a`, native exact, max 4.4e-16 over 402 rows; two moving opponents `mcr13-homing-two-moving-a`, P1 hit at 538, native exact over 211 rows, projectile `4.99e-9`; retargeting after P1 kill `mcr13-r219-homing-retarget-a`) | verified (bounded: one and two moving opponents, post-kill retargeting; world 41/42/43/47, course 10) | A purchased Homing shot with one moving and one parked opponent matches all three native trajectories and the projectile through edge expiry ([round 69](MCR-13-HOMING-MULTI-TARGET.md)); a target switch is inferred, not directly traced, and neither car is hit. Round 213 (`mcr13-homing-two-moving-a`): both P1 and P2 drive across the line of fire and Homing hits P1 at tick 538, matching native exactly. Round 219 (`mcr13-r219-homing-retarget-a`): after P2 destroys P1 at tick 532, Homing retargets toward P2 at tick 533 (`dir` turns `-0.000 -> -0.204` through tick 550). World 43 slopes/corner/airborne and world 47 crest/bank are covered in `MCR-13-TERRAIN-SLOPE-MATRIX.md`. |
| 2 | Plasma | `FUN_0040a680`-family edge and ground routines; reflection, no ground follow (row `+04` reflect, `+05` follow = 0) | Reflects off edges; does not follow ground (observed Z held); removed by the ground routine when it sinks below the stored ground | `fun-mode-session` (definition), `fun-projectile-original-trace-local-asset`, terrain runs in `MCR-13-TERRAIN-SLOPE-MATRIX.md` | prepared experiment: world 41 five bounces (`mcr13-t-w41-plasma-bounce-a`, 5.0e-9), world 42 ramp and face (`mcr13-w42-plasma`, `-face`, 4.8e-8), world 43 ramp and wall (`mcr13-w43-plasma`, 4.9e-9), descending slope (`mcr13-t-w43-plasma-desc`, 6.0e-8), world 47 crest (`mcr13-t-w47-plasma-crest-a`, 5.0e-9) | partial | Vehicle hit observed in three runs (`mcr13-plasma-veh-a` and `mcr13-r13-plasma-moving-d`: P1 60 to 30 at 517; `mcr13-r15-plasma-fast-e`: 60 to 30 at 635; native exact on health). Plasma fire, vehicle-impact and ground-impact requests are observed; audible playback remains unverified (`MCR-13-COMBAT-PRESENTATION.md`). In a matched two-driver world-47 setup, Plasma expires on rising ground at tick 601 while Quantumtorpedo climbs and later reflects (round 51, `MCR-13-TERRAIN-COVERAGE.md`). One prepared world-47 banked boundary reflection matches native for both Plasma and Quantumtorpedo ([rounds 63–64](MCR-13-TERRAIN-COVERAGE.md#rounds-6364-matched-plasma-and-quantumtorpedo-reflection-at-a-banked-boundary)); the original edge identity and other slope-wall configurations remain unverified. One prepared airborne world-41 shot crosses a boundary and matches the native trace after the muzzle yaw fix (round 52, `MCR-13-TERRAIN-COVERAGE.md`). Lateral bank: world 47 prepared shot matches through ground expiry at tick 586 (round 22, `MCR-13-TERRAIN-COVERAGE.md`); lateral wall bounce not run; the course-10 bridge deck is observed (layer switch and deck-wall reflections, [MCR-13-LAYERED-TERRAIN.md](MCR-13-LAYERED-TERRAIN.md)); world-40 overpass not run. Terrain edge-height operand D1: operand static, gate value not probed; closed branch observed at trajectory level (round 52). Round 17 audit: `MCR-13-ROUND17-NATIVE.md` section 3. |
| 3 | Missile | Acceleration 10, cap 7.5 (`FUN-MISSILE-ACCELERATION`); edge routine | Accelerating projectile; 40 damage; protection blocks it; removed at the course edge | `combat-scenario` (non-owner kill; protected non-owner shot), `fun-participant-combat` (hosted protected Missile), `fun-projectile-original-trace-local-asset` | direct observation (natural 2-player kill) + prepared: world 42 (`mcr13-w42-missile`, 8.9e-8), world 43 near boundary (`mcr13-t-w43-missile-bound`, 4.3e-8, edge removal 543 on both sides), world 43 steep ascent and edge expiry (`mcr13-r189-w43-missile-ascent`, 6.01e-8), world 47 lateral (`mcr13-t-w47-lateral-missile-a`, 9.0e-8), crest (`mcr13-t-w47-missile-crest-a`, 5.9e-8), descent (`mcr13-t-w47-missile-descend-a`, 6.0e-8) | verified (bounded: world 42 ramp, world 43 boundary, world 47 lateral bank, crest and descent; protected-shot cases native-checked against the recorded damage rules) | One purchased Missile hit on a scripted moving car matches original health, motion and impact cue ([round 46](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-46-purchased-missile-against-a-moving-target)); other moving configurations remain unverified. The accepted-hit explosion (slot 13) is drawn natively: eight captured frame indices and the float32 position match, and explosion pixels match where the backgrounds match ([MCR-13-PROJECTILE-IMPACT-SLOTS.md](MCR-13-PROJECTILE-IMPACT-SLOTS.md)); D-41 is closed for the vehicle-hit path. |
| 4 | Laser | Two shots, spread 0.06, world-41 edge removal (`FUN-LASER`) | Two-shot spread; removed at course edge | `fun-mode-session`, `combat-cues` (fire 398, hit 399) | direct observation (natural 2-player kill, `20261207T010353Z-2318028`) + prepared (world 42 ramp, `mcr13-w42-laser`, 8.2e-8; world 41 flat, world 43 slopes/corner/airborne, world 47 crest/bank, course 10 deck in `MCR-13-TERRAIN-SLOPE-MATRIX.md`) | verified (bounded: world 41/42/43/47, course 10 deck; natural two-car kill) | Fire and impact sounds (398, 399) are static-table and log-based; audible playback not observed. |
| 5 | Swarmer | Six-shot fan (static); hit timing predicate `FUN_0040a680` (D-29, fixed) | Six-shot fan. Hit timing against a parked car matches the Original after the D-29 fix | `fun-mode-session` (definition), `fun-projectile-owner`; `fun_pair_compare.py --weapon 5` (not a ctest) | direct observation (garage-bought volley on a parked Van opponent: two hits at 535 and four at 536; two-car replay `mcr13-swarmer-m4-b` and `-m4-c` exact over 402 rows, worst 3.4e-7) + prepared (world 42 ramp, `mcr13-w42-swarmer` and `-face`, 4.8e-7; tolerance 2e-5) | verified (bounded: parked opponent volley; world 42 ramp fan; one moving opponent crossing the fan) | Moving target: `mcr13-swarmer-moving-a` (round 19, [MCR-13-MOVING-TARGET-PILOTS.md](MCR-13-MOVING-TARGET-PILOTS.md)): P1 driven across the fan takes hits at 536, 537 and 538 (60 to 40 to 20 to 0), native exact (402 rows, projectile worst 2.4e-7). Other moving layouts not run. The world-43 near-boundary trajectory was sampled. Fire key 379 is observed as an enqueue in a prepared run (round 29); six impact requests match native order and position. Audible playback is not observed. |
| 6 | EMP-Missile | Damage 10 and EMP 360 (`fun_emp_effect_index`, static); EMP apply `FUN_0040e5a0` | Damage 10; EMP effect applied to an unprotected car; protection absorbs the EMP effect (health still drops by 10) | `fun-participant-combat` (EMP unprotected and protected, hosted; terrain sink read-only), `fun-projectile-owner`, `fun-emp-missile-pair-local-asset`, `combat-cues` (terrain routing), `combat-emp-latched-special` (P1 shooter, asset-free) | direct observation (garage-bought two-car hit on a parked Micro, `mcr13-emp-m4-a`: native exact over 402 rows, worst 1.3e-16; P1 shooter at a Nitro-bought P0, `mcr13-r15-emp-nitro-c2` with `--p1-weapon 6:1 --collision`: health and EMP counters exact over 512 rows, positions within 4.4e-9, `MCR-13-ROUND16-NATIVE.md` section 1) + prepared (`mcr13-w42-emp`, 8.9e-8) | verified (bounded: parked opponent; world 42 ramp; P1 as the shooter, one hit; one moving opponent crossing the line of fire) | Moving target: `mcr13-emp-moving-b` (round 19): P1 driven across the line is hit at 541 (60 to 50) with the EMP flag at 541, native exact (391 rows; flag, positions and velocities; projectile worst 4.9e-9). The fire at 504 misses the same moving car (`mcr13-emp-moving-a`, exact miss). Shielded moving contacts other than the round-40 mine case are not captured. Purchased P1 Active Armor against a purchased EMP missile takes 10 damage, spends protection, and blocks the EMP effect; native state and ordered cue requests match ([round 41](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-41-purchased-active-armor-against-a-purchased-emp-missile)). Fire key 379 static; audible playback not observed. Terrain sound at bound removal (lifetime event, weapon 6) is a native model; see the caveat in `MCR-13-COMBAT-PRESENTATION.md`. Native default upgrade levels are 2/2/0; the purchase profile has none (levels 0/0/0 used). |
| 7 | Quantumtorpedo | Acceleration 5, reflects, follows ground (static + runs) | Ground-following reflecting shot; owner immunity starts at tick 504 (slot byte `+0x2A` = 6) | `fun-projectile-original-trace-local-asset` (D-32 block), `fun-projectile-owner` | prepared experiment: world 42 ramp (`mcr13-w42-quantum`, 1.3e-7; `-face`, 1.3e-7), world 43 ramp (`mcr13-w43-quantum`, 1.2e-7, reflects off the wall at tick 569), flat bank run (`mcr13-t-w43-quantum-bank`: owner immunity exact on all 597 compared ticks, x, y, z and speed within 1.1e-7, tolerance 2e-5) | verified (bounded: world 42 ramp, world 43 ramp and bank; D-32 fixed) | World 47 lateral bank: direction reverses at tick 563 and the telemetry-driven native replay matches (round 23, `MCR-13-TERRAIN-COVERAGE.md`). A prepared world-47 crest ascent, plateau reflection and later descent match the native replay ([round 45](MCR-13-TERRAIN-COVERAGE.md#round-45-quantumtorpedo-crest-and-boundary-reflection)). Course-10 bridge deck: the layer-1 shot switches to layer 0 at tick 607 and matches; the layer-0 roads beneath it do not reflect it (no sign change through tick 700; [MCR-13-LAYERED-TERRAIN.md](MCR-13-LAYERED-TERRAIN.md)). Terrain beyond the listed poses remains unverified. |
| 8 | Disruptor | Persists; per-shot hit mask (`FUN-DISRUPTOR-PERSISTENCE`) | Persists after a hit; one projectile carries hit bits for aligned targets | `combat-scenario` (aligned targets), `fun-projectile-owner` | direct observation: garage-bought hit on a parked Micro from a Pickup (`mcr13-disruptor-m3-a`, native exact over 402 rows, worst 0); penetration of two aligned parked cars (`mcr13-three-disruptor-diag-b`: P1 60 to 20 at 528, P2 60 to 20 at 548, P0 untouched; three-car native replay exact over 402 rows per car, worst 0) + penetration of two moving cars (`mcr13-three-disruptor-moving-a`: P1 60 to 20 at 534, P2 60 to 20 at 558, native exact on projectiles `4.93e-9` and cars through tick 649) + prepared (`mcr13-w42-disruptor`, 8.8e-8) | verified (bounded: parked and moving opponents, two-car and three-car, one launch; Pickup model 3) | In `mcr13-three-disruptor-moving-a`, P1 and P2 collide car-to-car at tick 650 (92 ticks after both hits); ticks 480–649 match without `--collision`. A second three-car launch timed out in the menus (`mcr13-three-disruptor-a`). |
| 9 | Cluster fragment | Eight shots, reflects (prepared owner hit, three reflections); spawn at mine expiry | Eight fragments on clustermine expiry; reflect; attributed to the deployer | `fun-rear-contact` (natural expiry reports the deployer; hit-consumed cluster makes none), `fun-projectile-owner`, `fun-rear-pair-local-asset`, `fun-rear-pool` | direct observation: purchased expiry at tick 612 with eight fragments (`mcr13-w42-clustermine`, 5.0e-9; `mcr13-cluster-m6-rear-a`, 7.7e-9 over 202 rows) + fragment hit on a parked P1 (`mcr13-cluster-m6-frag-b`: P1 60 to 40 at 739, native exact over 302 rows, worst 1.1e-8) + reflected fragment hit on moving P1 (`mcr13-r220-cluster-reflect-moving-c`, 302 rows exact) | verified (bounded: natural expiry, parked/moving hits, wall-reflected moving hit) | Moving car: `mcr13-cluster-moving-a` (round 19) takes fragment hits at 668 and 687; `mcr13-r220-cluster-reflect-moving-c`: slot-4 fragment reflects off the world-41 wall at tick 695 (`dir` `(-1,0)` to `(0.96,-0.26)`) and hits moving P1 at tick 736 (`60 -> 40 -> 0`), native exact over 302 rows (`projectiles` max `5.00e-9`, `rear_items` `3.12e-9`). Full-pool eviction is compared in a prepared original allocator clone (round 65, `MCR-13-REAR-POOL-LIMITS.md`); full-pool fragment expiry remains unobserved. Visual: the native viewer draws DAT 357 effect 22 (8x7 BM15, one frame; [LASER evidence, pass V1](MCR-13-LASER-PRESENTATION.md#observed-in-existing-original-captures-pass-v1)) through the type-1 sprite compositor. No original fragment frame has been captured, so pixel parity is not claimed. |

### Accepted-hit and terrain impact effects (2026-12-11)

Scope: the sprite effect pool entries the Original spawns for accepted vehicle hits (`FUN_00412650`) and projectile terrain expiries (`FUN_004128f0`), in `MCR-13-PROJECTILE-IMPACT-SLOTS.md`.

| Weapon | Effect records (Original vs native) | Evidence class | Status | Remaining |
| --- | --- | --- | --- | --- |
| 0 Machine gun | Vehicle hit, slot 11 attached (`mcr13-t3-mg-hit-b`, 13 vs 13 bit-exact); terrain expiries (`mcr13-t1-mg-wall-a`, 24 vs 24 bit-exact) | direct observation + prepared replay | verified (records only) | Pixels; RNG of the spawn; ID-0 visual in the native window |
| 1 Homing | Vehicle hit, slot 13 world (`mcr13-t6-homing-hit-d`, 19 vs 19) | direct observation + prepared replay | verified (records only) | Pixels |
| 2 Plasma | Vehicle hit, slot 15 attached (`mcr13-t7-plasma-hit-a`, 9 vs 9); ground expiry (`mcr13-r202-w43-plasma-original`, 2 vs 2) | direct observation + prepared replay | verified (records only) | Pixels |
| 3 Missile | Vehicle hit slot 13 (earlier capture, timing and position exact); edge and wall expiry (`mcr13-t11-missile-wall-a`, 15 vs 15, z one float32 ULP off) | direct observation | verified (records only) | Pixels after 531; 570-pixel native change at 427 |
| 5 Swarmer | Vehicle hit, slot 13 world (`mcr13-t8-swarmer-hit-a`, 30 vs 30) | direct observation + prepared replay | verified (records only) | Pixels |
| 7 Quantumtorpedo | Vehicle hit, slot 20 world (`mcr13-t9-quantum-hit-a`, 37 vs 37 impact records; 37 slot-24 destruction records excluded) | direct observation + prepared replay | verified (records only) | Round 22: slot 24 is produced at the kill (frame and countdown match, position exact; `MCR-13-PROJECTILE-IMPACT-SLOTS.md`); the cosmetic end state matches at tick 584; pixels as round 21. Round 23: the seeded `mcr13-x2-quantum-kill-pix-a` replay with the Original's P0 model 0 matches slot 24 and slot 20 (8 of 8 records exact) and the projectile compare (max difference 4.9e-9) |
| 8 Disruptor | Vehicle hit, slot 19 attached (`mcr13-t10-disruptor-hit-a`, 125 vs 125) | direct observation + prepared replay | verified (records only) | Pixels |
| 9 Cluster fragment | Parked-car hit captured (`mcr13-x2-cluster-frag-pix-a`: slot 13 at 698, 705, 729; native pair `mcr13-x1-cluster-frag-a`, all match); 11 RGB565 blits exact | direct observation + pair + pixel | verified for a parked car; the vehicle-hit cosmetic draw at 697 is replayed with the seed (round 23: `COSMETIC,697,3539360597,159719620`, the Original's transition; D-42) | Moving-car fragment hits; pre-race draws are seeded (D-42) |
| Mines (EMP, standard), cluster expiry | Contact and expiry records captured (`mcr13-x1-mine-contact-a`, `mcr13-x1-emp-mine-contact-a`, `mcr13-x1-cluster-contact-a`: slots 13, 12 and 18 matched in native pair replays); 35 RGB565 blits exact (`mcr13-x2-*-pix-a`) | direct observation + pair + pixel | verified for one contact per type; zero cosmetic draws on both sides | Mine layer captured only at layer 0; pool saturation (D-42, D-43 for slots 14 and 24) |

Prepared replays use fire tick 504, the Original's observed projectile spawn for a scripted fire at 500 (all six runs). The fire-to-spawn latency of the native game is not measured here.

## 2. Rear items (`FunRearMineWorld`, IDs 0-4)

Native: `include/mcr/simulation/fun_rear_mine_world.hpp` (deploy and contact
pass, shared object pool with `FUN_0040f630` slot allocation and eviction, see `fun_rear_pool.hpp`).
Charges: `include/mcr/simulation/fun_refill.hpp`.

Each row is one purchased or prepared run in which participant 0 deploys and
scripted participant 1 makes the non-owner contact. Stationary and scripted contact
only; no moving target.

| ID | Item | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | Standard mine | Rear object pass `FUN_0040f900`, `FUN_0040fcd0`, `FUN_004101c0`, `FUN_0040f630` (static); initial count (`MCR-13-EQUIPMENT-CAPACITY.md` section 1.3) | Deploy; 30 damage to a non-deployer; consumed on hit; deployer attribution | `fun-rear-contact`, `combat-scenario`, `fun-participant-combat` (hosted mine: damage, protection, kill credit), `fun-rear-pool` | direct observation (purchased non-owner contact, `mcr13-mine-m4-rear-b`: P1 hit at tick 600 for 30, deployer 0, consumed; native replay exact over 142 rows, worst 1.2e-9) | verified (bounded: one non-owner contact, scripted P1, model 4) | Placement on the Micro: the garage-bought attempts (`mcr13-mine-buy-a/b/c`) produced no deploy, because the Micro cannot mount the mine. Hosted deployers are fixed-pose. |
| 1 | Oil | Same object pass (static) | Hazard on contact: recovery 180 from the contact tick, no damage, object persists | `fun-rear-contact`, `original-physics` | direct observation (`mcr13-oil-m4-rear-a`: recovery 180 from tick 601, no damage, persists; native replay exact over 142 rows, worst 1.2e-9) | verified (bounded: one prepared contact, scripted P1; one natural course-oil contact, round 211) | Natural rear-oil contact not captured. Round 211: a natural course oil (world 49, record type 0, no mine) matches the Original's contact tick 539 and recovery latch, with P0 and P1 positions exact over 202 rows (`R211`; [section 23](MCR-13-REAR-POOL-LIMITS.md#23-course-hazard-oil-capture-flag-and-object-contact-formula-round-211)); the cue tick base and the same-tick mine case remain open. Hazard physics consumers are listed in `MCR-13-DAMAGE-HANDLING-EFFECTS.md`; not re-checked against every consumer. |
| 2 | Glue | Same object pass (static) | Hazard on contact: sets the glue flag `+0x7a6`, persists | `fun-rear-contact`, `fun-rear-pair-local-asset`, `original-physics` | direct observation (`mcr13-glue-m4-rear-b`: flag at 601, P1 speed 1.907 to 0 at 602; native exact over 142 rows, worst 1.2e-9) | verified (bounded: one contact, scripted P1, speed stopped; one moving-car contact at a second speed, round 19) | Moving car at 1.40 units/s: `mcr13-glue-moving-a` (round 19): flag set at 542, P1 speed 1.43 to 0.04 at 543, native exact (142 rows, position worst 9e-10 on P0 and exact on P1). Glue on P0 and a lateral crossing are not captured. The original has no grip or steering effect from glue (static). |
| 3 | EMP-Mine | Same object pass; `FUN_0040e5a0` EMP ordering (static) | EMP on contact: 10 damage, then the EMP effect (mask 8 = forced steering, counter 360) or the shield; consumed | `fun-rear-contact`, `fun-rear-pair-local-asset` | direct observation (`mcr13-emp-mine-m4-rear-a`: P1 60 to 50 at tick 600, mask 8, counter 360; native replay exact over 142 rows, worst 6.8e-9) | verified (bounded: unprotected contact) | One prepared protected moving target takes 10 damage, spends protection and receives no EMP, matching native ([round 40](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-40-prepared-active-armor-against-a-purchased-emp-mine)); purchased target armor and other configurations remain unverified. The EMP mine contact plays no sound (key -1, static). |
| 4 | Clustermine | Same object pass; fragments as in section 1, row 9 (static) | Spawns eight fragments on natural expiry; no fragments when consumed by a hit | `fun-rear-contact`, `fun-projectile-owner`, `fun-rear-pair-local-asset`, `fun-rear-pool` | direct observation (purchased pilot `mcr13-cluster-m6-rear-a`: live from 504, freed at 612, eight fragments; native rear-item set and fragments match, worst 7.7e-9 over 202 rows) | verified (bounded: natural expiry with eight fragments; fragment hits on a moving P1, round 19) | Fragment hits on a moving P1 captured: `mcr13-cluster-moving-a` (hits at 668 and 687, native exact; section 1, row 9). Full-pool eviction is integrated but not captured on an Original full pool. |

Charges: the initial count and the refill are static-verified for every rear item
(one charge per garage level; `MCR-13-EQUIPMENT-CAPACITY.md` section 1.3). The purchase of
one mine, oil, glue, EMP mine and cluster charge is observed in the purchased runs above.

Visual status of the ground items (pass V6, `MCR-13-LASER-PRESENTATION.md`): each of the five items has
eight captured original blits, and the native compositor on the captured original backgrounds, origins,
frames and spans reproduces every pixel with 0 RGB565 mismatches (10,486 changed pixels in total). The
native rear path uses these banks and the course runs for layer 0. Still open: frame-level native
placement (no camera in purchase runs), draw order against car and effect sprites, occluded and
non-zero-layer draws. The rear visual row is therefore bounded, not fully verified.

## 3. Specials (4)

Native: `include/mcr/simulation/fun_extra.hpp` (Nitro, Jumpjets),
`include/mcr/simulation/combat_scenario.hpp` and `include/mcr/app/fun_loadout.hpp`
(Ram-Booster source flag, protection charge).

| Special | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Ram-Booster | Car-to-car routine `FUN_0040d9b0` reads the other car's `+0xb08` (static, confirmed at runtime); garage writer `FUN_004229f0` (test `0` sets `+0xb08 = 1`, `MCR-13-EQUIPMENT-CAPACITY.md` section 4) | Garage special copied to `fun_ram_booster_source`; the opt-in Fun drive-loop pass (`resolve_fun_vehicle_collisions`) and the opt-in `CombatScenario` pairwise step read it through the other car | `combat-vehicle-collision`, `vehicle-collision` (captured tick-598 regression), `fun-rear-pair-local-asset`, `fun-garage-transfer`, `fun-vehicle-collision-pass` | direct observation (purchased two-car contact, `mcr13-ram-buy-m4-a`: P1 takes 31 at tick 598 against 7 in the control `mcr13-ram-control-m4-a`; native pair replay exact on health, positions and yaw, worst 3.0e-8 over 202 rows, both runs) | verified (bounded: one purchased two-car approach contact and one purchased separating contact, model 4) | The viewer enables car-to-car collision in Fun sandbox sessions with equipment; no live race with the pass enabled has been captured. Spark (`FUN_00443fc0`) not compared. `c > 0` is observed at about 0.8 planar speed without the booster (rounds 16 and 17) and with a purchased Ram-Booster (`mcr13-r213-ram-sep-a`: P1 60 to 49 at tick 500, 211 rows exact, max XY 2.5e-8; `MCR-13-CAR-COLLISION-RAM-BOOSTER.md`). Higher speeds and other angles remain unobserved. |
| Active armor | Damage routine `FUN_0040ef00`, protection window (15, 1000) (static + prepared); garage writer `+0xb09` (`MCR-13-EQUIPMENT-CAPACITY.md`) | Blocks one hit and spends one protection charge | `fun-damage-effects`, `fun-session-lifecycle` (protection then destruction), `combat-scenario` (protected cases), `fun-participant-combat` (hosted protected Missile and mine) | direct observation: garage purchase by participant 1 (`mcr13-p1-armor-m2-a`, model 2: flags at 480, Missile absorbed at 530, second Missile 80 to 40 at 650; native exact over 402 rows, worst 5.6e-17) + prepared P1 armor state (`mcr13-t-armor-missile-a`, native exact over 402 rows, worst 1.9e-16) | verified (bounded: Missile, EMP-Missile, Standard mine and Ram-Booster collision, purchased P1 armor) | One prepared P1 Active Armor charge blocks a purchased standard mine and is consumed, matching native health, protection and motion ([round 39](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-39-prepared-active-armor-against-a-purchased-standard-mine)). Purchased P1 armor also blocks the EMP effect, though not its 10 damage, from one purchased EMP missile ([round 41](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-41-purchased-active-armor-against-a-purchased-emp-missile)). A purchased Missile against purchased P1 armor produces the original shield cue in the native projectile stream ([round 42](MCR-13-COMBAT-PRESENTATION.md#round-42-ordinary-missile-shield-cue-on-a-hosted-target)). A prepared P1 protection charge blocks one purchased Ram-Booster collision, with matching health and shield/spark requests ([round 44](MCR-13-COMBAT-PRESENTATION.md#round-44-protected-collision-with-a-purchased-ram-booster)). Round 212 (`MCR-13-DAMAGE-HANDLING-EFFECTS.md`): purchased P1 armor also blocks a purchased standard mine (`mcr13-p1-armor-mine-b`, tick 647, shield key 416, 211 rows exact) and a purchased Ram-Booster collision (`mcr13-p1-armor-ram-a`, tick 590, shield 416 + spark 368, second hit 80 to 77 at 671, 221 rows exact, max XY 2.8e-8). Ammo Up replenishment of Active Armor (`FUN_0040ed20` `0x40ed54..0x40ed60`: `car+0xb8c = car+0xb09`) is statically verified and dynamically observed in `mcr13-r226-ammo-armor-b` (`b8c` 1 to 0 at tick 529 with key 416, then 0 to 1 at tick 650 on prepared Ammo Up with keys 419/423; `MCR-13-EQUIPMENT-CAPACITY.md`). The `+0xa14` latch, low-health ring and bounded plume presentation are modelled; a prepared world-41 comparison aligns particle velocities after course-object RNG initialization, while full-scene parity remains open ([round 127](MCR-13-LASER-PRESENTATION.md#course-object-rng-and-aligned-plume-round-127)). The unarmored control of the purchase route did not launch (two attempts). |
| Nitro | `activate_fun_nitro`, `FUN_0040aef0`, `0x40b229..0x40b3b8` (static) | Action edge; acceleration and duration; EMP deferral of the edge | `fun-mode-session`, `combat-cues`, `combat-emp-latched-special` | direct observation (pass V5, `mcr13-v5-nitro-m4-e3-b`: model 4, levels 3/0/0, Nitro ID 1 with `FUN_EXTRA_DIK=0x39`, charge 1 to 0 at tick 504, speed 2.786 at 550 against 1.727 unboosted, native exact over 900 ticks, worst 9e-7; [MOVING-TARGET scenario 5](MCR-13-MOVING-TARGET-PILOTS.md#scenario-5-engine-level-3-drive-nitro-and-jumpjets-verified-bounded)) + round 15 (`mcr13-r15-nitro-space-b`: purchased Nitro, model 7, levels 0/0/0, SPACE 500 to 506, 760 ticks; native positions and velocities within 2.3e-7, live charge exact, boost end included; stored compare `drive_compare.json`, round 18) + round 215 (`mcr13-r215-nitro-slope-a`: world-47 ramp, model 4, levels 0/0/0, 502 ticks exact including barrier impact at 950, worst Z `2.98e-8`, VZ `6.53e-8`) + EMP-latched press (round 16, `mcr13-r15-emp-nitro-c2`, native replay exact on EMP window, boost start and timer) + prepared (`mcr12-nitro-prepared`, raw absent from this checkout) | verified (bounded: model 7 at level 0, model 4 at level 0 ramp and level 3 flat; one EMP-latched press) | Other models, upgrade levels other than 0 and 3, and natural acquisition not checked. The round-12 prepared raw (`analysis/raw/qa-harness/mcr12-nitro-prepared`) is still absent, so it does not count. The EMP-latched press (`mcr13-r15-emp-nitro-c2`) is observed in the Original and replayed natively with a P1 shooter (round 16: EMP 527 to 887, boost from 888, boost timer exact over 512 rows; `MCR-13-ROUND16-NATIVE.md` section 1). One EMP case only. |
| Jumpjets | `activate_fun_jumpjet` (static); purchased refill `1 -> 0 -> 1` (`FUN-MODE-RULE-STATIC.md`, purchased Jumpjet Ammo Up) | Launch and airborne; refill per extra | `fun-mode-session`, `combat-cues`, `fun-session-lifecycle` | direct observation, with stored native compares (`drive_compare.json`, regenerated in round 18 by `fun_drive_compare.py --extra-id 0`): round 15 `mcr13-r15-jump-space-a` (stationary on flat ground, 700 ticks: z 1.7e-9, vz 1.0e-8, live charge 1 to 0 at 504 exact); round 16 `mcr13-r16-jump-move-b` (SPACE with throttle held, planar speed 1.19, 620 ticks: x, y, velocity, z within 1.3e-9, vz within 1.1e-8); round 17 `mcr13-r17-jump-slope-a` (world 47 ramp, pitch 0.166 rad, 502 ticks: z 9e-8, vz 2.9e-8, charge exact, launch term residual -1.1e-8) | verified (bounded: model 0 at level 0, and model 3 at level 3 in `mcr13-v5-jump-m3-e3-b` (charge 1 to 0 at 504, native exact over 900 ticks, launch `vz` residual 5e-9); launch from rest and while moving on flat ground, and one launch up a ramp) | A stationary flat-ground arc through descent, rebounds and final landing matches contact state at all 202 captured ticks ([round 33](MCR-13-SPECIAL-ACTIVATION.md#round-33-purchased-jumpjets-complete-stationary-flat-ground-arc)); a fresh moving flat-ground arc also matches through final landing in `mcr13-r34-moving-jump-a` ([round 34](MCR-13-SPECIAL-ACTIVATION.md#round-34-purchased-jumpjets-moving-flat-ground-landing)). One prepared uphill landing and plateau transition match all 552 recorded contact states ([round 35](MCR-13-SPECIAL-ACTIVATION.md#round-35-purchased-jumpjets-uphill-landing-and-plateau)); a prepared downhill launch and landing also match 402 contact states ([round 36](MCR-13-SPECIAL-ACTIVATION.md#round-36-purchased-jumpjets-on-a-downhill-ramp)). Other slopes, speeds, models and levels remain unchecked. The round-10 refill raw (`1 -> 0 -> 1`) is not in this checkout. |

## 4. Vehicle upgrades (engine, tires, armor; 8 models; levels 0-5)

Native: `include/mcr/simulation/original_physics.hpp`,
`src/simulation/original_physics.cpp`, `include/mcr/app/fun_loadout.hpp`
(`fun_vehicle_parameters`), garage in `include/mcr/app/frontend_garage.hpp`.

| Category | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Motor (engine) | `FUN_0040d440` arithmetic, instruction-level (static; `MCR-13-UPGRADE-FORMULAS.md`) | Recovered arithmetic for engine, tire and armor levels 0-5; the golden table checks each model, category and level | `original-upgrade-formula` (8 models x 3 categories x levels 0-5; 14 runtime rows), `fun-upgrade-runtime-unit`, `fun-garage-transfer` | static (formula) + direct observation (twelve purchased-state runs at tick 504, `analysis/raw/qa-harness/mcr13-upgrade-*`: top speed `+0x848`, acceleration `+0x868`, nominal `+0xaa8` and maximum health, all six values bit-identical to native in every run) | verified (bounded: parameter values at tick 504 on all 8 models; driving from rest for engines 0, 3 and 5 over 1000-1100 ticks, max error 2.5e-6, `MCR-13-UPGRADE-DRIVE-PARITY.md`, `combat-scenario` pins motor 3 and motor 5 from rest; steady-state terminal speed `mcr13-r223-topspeed-a`, 450 ticks, max `4.17e-8`) | Uphill/downhill at 5/5/5 is verified (`mcr13-r218-ramp-555-a`, max `2.19e-7`). Turning on models other than 0 and 1–7 at 5/5/5, collision recovery and nitro interaction at non-0/3 levels are not measured. The theme-5 branch is not modelled. |
| Tires / traction | Same routine (static) | Tire factor on the acceleration parameter, per the same arithmetic | `original-upgrade-formula`, `original-physics`, `fun-drive-compare-unit` (level guard) | static + the same twelve runs (acceleration `+0x868` bit-identical for every tire level used) + curve runs at tires 0, 2, 4 and 5 (steering, braking, barrier contact, 1000 ticks, max error 6.4e-7) | verified (bounded: parameter values at tick 504; curve driving at tires 0, 2, 4, 5 on model 0) | Tire has no effect on the straight-throttle trajectory in this range (native check), so the tire effect is seen only in steering and braking. The curve pins are Wine-script runs, not C++ traces. Oil and glue contact, slopes and other models are not measured. GOAL section 11 warns against reducing this to a single multiplier. Requested tire 5 on motor 3 bought tire 4 (snapshot); the guard now rejects that mismatch. |
| Armor | Same routine (static); `+0xa14` latch | Maximum health step per level (`20 * units + 20 * armor`, native setup per GOAL section 11) | `original-upgrade-formula`, `fun-damage-effects` | static + the same twelve runs (maximum health `+0x904` equal in every run) | verified (bounded: maximum health at tick 504; health at three barrier contacts with armor 5, `mcr13-t-m0-t5a5-straight`, equal to native, `MCR-13-UPGRADE-DRIVE-PARITY.md`) | The [R229 comparison at 80 and 160 maximum health](MCR-13-UPGRADE-DRIVE-PARITY.md#r229-purchased-armor-and-respawn-on-world-46) reproduces zero health, destruction and restored maximum health on a prepared world-46 hazard. Other models and damage sources during reactivation remain open. |

Open items from `MCR-13-UPGRADE-FORMULAS.md`: the theme-5 branch is not
modelled (unverified for any other course); the second caller's three-push
stack imbalance is observed and unresolved (it does not change the
arithmetic); the descriptor-field reading of the caller is inferred, though
the runtime run on model 0 confirms the role mapping for distinct levels.

## 4b. Steering, throttle and reverse input

Native: `include/mcr/simulation/original_physics.hpp` (`original_input_from_drive_keys`),
`src/simulation/original_physics.cpp` (6-tick latch, smoothing, throttle direction),
`src/app/native_original_drive_loop.cpp` (`map_drive_keys_to_original_input`).

Original source of truth for every row: poll `0x447f50` (steer `key(0) - key(2)`,
throttle `key(1) - key(3)`), key query `0x42aa70`, default bindings `0x42a000`
(RIGHT, UP, LEFT, DOWN), latch `0x40d2b0`, throttle direction `0x409185` (static,
`MCR-13-PAIR-REPLAY-STEERING.md`).

| Path | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- |
| Steer left (P0) | Left = -1, latched on every sixth tick | `original-physics` (`test_steer_mirror_and_drive_key_mapping`), `combat-scenario` (left steer window, model 4) | direct observation (`mcr13-mine-m4-rear-b`, left steer window, native replay exact over 142 rows, worst 1.2e-9) | verified (bounded: model 4, one window) | Analog input not decoded (observed values are exactly ±1.0). |
| Steer right (P0) | Right = +1, latched on every sixth tick | `combat-scenario` (right steer window, model 0, embedded Original trace `kOriginalRightSteerTrace`, tolerance 1e-6) | direct observation (`mcr13-mine-buy-b` polls 546..623; `right_steer_native.csv`; full-course replay matches to 6e-8 over 546..700, `MCR-13-PAIR-REPLAY-STEERING.md`) | verified (bounded: model 0, one window, tolerance 1e-6 in the test and 6e-8 in the full-course replay) | The pair comparison JSON for this run is not in this checkout; the match is re-checked by the embedded trace only. Driver 2 has no right steer. |
| Throttle (forward) | Up = +1 throttle, latched; opposite keys cancel | `original-physics` (key mapping) | direct observation (driver 2, `mcr13-p2-steer-a`, throttle segment, native exact over 207 rows, worst 1.4e-8) | verified (bounded: driver 2, world 41) | Driver 0 throttle on the listed runs is not compared separately. Other worlds and speeds not run. |
| Reverse and brake | Down = -1 (brake or reverse), latched; reverse from rest and brake through zero | `original-physics` (reverse sign), `combat-scenario` | direct observation, world 41, both drivers (`mcr13-rev-both-a` worst 8.9e-16, `mcr13-rev-both-b` worst 1.8e-15, over 202 rows); driver 2 reverse with left steer (`mcr13-p2-steer-a`, worst 1.4e-8, 207 rows); world-47 ramp high-speed brake and reverse (`mcr13-r222-slope-reverse-a`, model 0 at 3/3/0, `vx +2.21 -> -2.36`, 500 ticks, `max_x 1.29e-9`, `max_z 1.49e-8`); world-41 reverse into barrier (`mcr13-r224-rev-barrier-b`, 850 ticks, hits at 769 and 811, `health 0.0`, `max_x 9.87e-8`) | verified (bounded: world 41 flat/barrier and world 47 ramp; course-24 solo divergence in `DEVIATIONS.md`) | Measured open divergence outside MCR-13: the solo course-24 reverse-phase drift (`docs/DEVIATIONS.md`, course-24 note, decided at tick 283). |

## 5. Pickups

| Pickup | Original source of truth | Recovered behavior | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Ammo Up | Definition 10 contact in `FUN_0040fcd0` (case entry `0x40ffd5`, event 5; refill call `0x410003`, no full check), refill `FUN_0040ed20` (static); replacement from `FUN_00422e00` ([pickup replacement](MCR-13-PICKUP-REPLACEMENT.md)) | Refill per slot: front `level x capacity`, rear `level`, extras raw level; absolute and idempotent (`refill_fun_equipment`); consumes the object, sound 419 and one replacement (423), also at full ammo | `fun-session-lifecycle` (refill, exhaustion), `fun-garage-transfer`, `fun-mode-session` (pickup), `fun-pickup-replacement-local-asset` (three Ammo Up replacement positions, RNG and draws), `fun-flag-world` (inactive refusal) | direct observation: natural depleted `0 -> 1` at tick 1011 (`mcr13-pickup-route-f`) and natural full-ammo drive-over at 3178 with ammo unchanged (`mcr13-pickup-route-d`), each with keys 419 and 423; prepared purchased Laser contact (`mcr13-r38-ammo-pickup-a`, [round 38](MCR-13-EQUIPMENT-CAPACITY.md#round-38-purchased-laser-and-prepared-ammo-up-contact)); purchased rear mine `mcr13-r214-ammo-rear-a` and purchased Nitro `mcr13-r214-ammo-nitro-a` (`0 -> 1` at tick 650 with keys 419/423); Active Armor refill `mcr13-r226-ammo-armor-b` (`b8c: 0 -> 1` at 650); EMP-disabled refill `mcr13-r216-emp-pickup-a` (`0 -> 1` at 650 while EMP-jammed); destroyed-car refusal `mcr13-r217-destroyed-pickup-a` (ammo stays `0` at 650, no `419`/`423` cues); native replacement bit-exact on those captures | verified (bounded): front Laser, rear mine, Nitro, Active Armor, EMP-disabled refill, destroyed refusal, world 41, natural and prepared | The `Ammo up!` banner text is implemented and unit-tested (`FUN_0043d5a0`/`FUN_0043fdd0`); worlds other than 41 remain open. |
| Armor Up | Definition 9 contact, `0x410034..0x410081` (static; `MCR-13-EQUIPMENT-CAPACITY.md` section 3.1): event 4, latch clear, health = maximum, `+0x58d8++` | Maximum health step per level; latch cleared (`fun_armor_up_pickup`); one armor replacement (423), placed before any ammo replacement | `fun-low-health-latch` (Armor Up through `FunRefillWorld::collect` on a synthetic triangle course), `fun-pickup-replacement-local-asset` (four armor replacement positions, RNG and draws), contact check in the same test (captured ticks 1776 and 1777) | direct observation: natural health 38, 50, 53, 55 and 57 to 60 (`mcr13-pickup-route-f` 1777, `mcr13-pickup-route-d` 2098 and 3858, `mcr13-pickup-flag-audio-a` 2142 and 3205), each with key 420; prepared 20 to 60 with latch cleared (`mcr13-r37-armor-pickup-a`, [round 37](MCR-13-EQUIPMENT-CAPACITY.md#round-37-prepared-armor-up-latch-and-positional-cue)); native contact timing and replacement placement match the natural captures; health, latch and cue match the prepared capture | verified (bounded): natural and prepared, health below 60; full health observed (round 211) | Full-health pickup: consumed with health 60 unchanged and replacement 423 in the same tick (world 49, `mcr13-c49-oil-a`, tick 576); the maximum step itself is static. Destroyed-car or EMP-disabled refusal (static only), live Wine banner capture (the `Armor up!` banner text itself is implemented and unit-tested via `FUN_0043d5a0`/`FUN_0043fdd0`), and worlds other than 41 and 49 remain open. |
| CTF and Keep flag (kind 23, key 421) | Definition 11 contact, `FUN_0040f900` → `FUN_0040fcd0` case `0x410083` (static; `MCR-13-ROUND16-NATIVE.md` section 2): consumes the flag object, stores the car index as carrier, enqueues key 421 unpositioned, no RNG draw; native contact radius 0.05 (`fun_flag_world.cpp`) | Contact with no flag carried sets the carrier and plays key 421 once; Capture and Keep (`FunFlagWorld::flag_collected_by`, drive-loop cue) | `fun-flag-world` (pickup record, carrier, loss), `combat-cues` (key 421 row, routing, preload), `fun-object-pass` (same-tick order with mines, carrier after pass) | direct observation: one natural pickup at tick 2540 (`mcr13-pickup-flag-audio-a`): carrier `0xffffffff` to 0 and one key 421 in the same tick, no RNG draw; the captured onset fits the native 0.05 radius (mirror check, not pinned) | verified (bounded): natural world-41 CTF pickup (carrier and key 421 enqueue in one tick), contact boundary pinned in round 211 (`fun-flag-world`, asset-free; ticks 2534, 2539, 2540); Keep and CTF captures from MCR-12 | Audible playback of key 421 is not captured (the enqueue is). The native chain to the mixer is tested offline (`combat-audio-playback`, `combat-audio-local-asset`; round 17). The 0.0892 cited in MCR-12 is the probe half-length `+0x80c`, not the contact extent (`+0x7e0` 0.0453 plus 0.05; reconciled in round 211, [section 23](MCR-13-REAR-POOL-LIMITS.md#23-course-hazard-oil-capture-flag-and-object-contact-formula-round-211)). The flag allocation owner (-1) and the window shared with mines are static-verified (round 211). The owner-latch path of the contact pass is still the native model. Destroyed or EMP-disabled refusal and capture timing are static only; the flag has no banner (static). Round 209 same-tick order is native only ([section 21](MCR-13-REAR-POOL-LIMITS.md#21-static-course-objects-and-flag-contact-order-round-209)). |

## 6. Damage paths (GOAL section 18: direct, self, environmental, vehicle collision)

| Path | Original source of truth | Native implementation | Regression tests | Evidence class | Status | Remaining deviations and blockers |
| --- | --- | --- | --- | --- | --- | --- |
| Direct projectile to vehicle, with protection and EMP | Damage `FUN_0040ef00`, EMP `FUN_0040e5a0` (static); owner-immunity predicate `FUN_0040a680` (D4 resolved as the replay's vehicle model, `MCR-13-TERRAIN-SLOPE-MATRIX.md` section 5) | `apply_fun_projectile_damage`, `record_fun_damage_penalty` (`include/mcr/simulation/fun_damage.hpp`), `FunFrontProjectileWorld::update`, `original_projectile_vehicle_contact` | `fun-participant-combat`, `combat-scenario`, `fun-damage-effects`, `fun-projectile-original-trace-local-asset`, `fun-emp-missile-pair-local-asset` | direct observation (natural two-car kill, parked-car hits, EMP, protection; the pair compares in section 1 and 3) | verified (bounded) | Natural multi-vehicle damage with a moving second car not captured. |
| Self damage (owner contact, own shot) | Deployer-caused damage in the rear pass (static) | `FunRearMineWorld::contact_pass`, `FunCombatAttribution::self_source_eligible` | `fun-rear-contact`, `combat-scenario`, `fun-projectile-owner` | direct observation (`mcr13-r221-natural-own-mine-a`, `mcr13-r225-self-mine-lethal-b`, `mcr13-r228-cluster-penalty-b`) + prepared experiment | verified (bounded: natural own-mine return, zero and negative health after Clustermine contact, prepared own-mine return, returning Quantumtorpedo, type-2 hazard) | The type-2 hazard self damage (source 0, 20 per hit, `mcr13-r13-haz46-a`) is observed and native exact. A returning Quantumtorpedo self-contact is observed and replayed in world 47 (round 24, `MCR-13-TERRAIN-COVERAGE.md`). A garage-purchased standard mine and prepared owner return were captured in `mcr13-r32-own-mine-a`: 100 to 70 health, mine removal and native health/XY/planar velocity exact over 142 rows ([round 32](MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md#round-32-purchased-standard-mine-prepared-owner-return)). Round 221 (`mcr13-r221-natural-own-mine-a`): natural owner return without teleportation (drop at 504, drive forward `507:555`, reverse `556:700`, hit at tick 651, `100 -> 70` source 0), matching native over 222 rows (`max X 2.87e-12`, `rear_items 1.54e-9`). R225 leaves P0 active at zero. R228 crosses below zero at 621, loses a point and respawns at 741 ([signed source and timer comparison](MCR-13-DAMAGE-HANDLING-EFFECTS.md), `fun-rear-pair-local-asset`). |
| Environmental (barrier, hazard, countdown) | Barrier `FUN_00408470`, `FUN_00409650`; hazard sound (D3) | `record_fun_damage_penalty`, `TimeTrialSession::update_countdown` | `fun-damage-effects`, `time-trial-session`, `time-trial-hud` | static (D1, D2 fixed); D3 has no contact key, loop 417 recorded | partial | D3: the type-2 hazard contact enqueues no key (Original audio log, `mcr13-r13-haz46-audio-a`, `id=-1` at 539); its loop is key 417 (round 17). The hazard damage is observed (`mcr13-r13-haz46-a`, P0 60 to 40 at 539, native exact). The R13 parked control now matches all 62 ticks with `--pose-at`, including 20 damage every 24 ticks at 499, 523 and 547. The course barrier that the right-steer run touches at tick 624 (health 60 to 52) is reproduced by the full-course replay, not by the flat-ground fixture. The countdown part has no damage evidence. |
| Vehicle collision (car to car) | Car-to-car routine `FUN_0040d9b0`, AABB `FUN_0040d850` (static) | `resolve_vehicle_collision` (`include/mcr/simulation/vehicle_collision.hpp`); opt-in pair pass `resolve_fun_vehicle_collisions` (`include/mcr/simulation/fun_vehicle_collision_pass.hpp`) in the Fun drive loop; opt-in pairwise step in `CombatScenario` | `combat-vehicle-collision`, `vehicle-collision`, `vehicle-collision-extents`, `fun-rear-pair-local-asset`, `original-physics`, `fun-vehicle-collision-pass` | direct observation with stored pair compares run with `--collision` (`pair_compare.json`, tolerance 2e-5): a head-on approach at one speed between unequal models (`mcr13-r13-unequal-b`, exact); a boosted approach, `c = -1`, with a P1 shooter (`mcr13-r15-emp-nitro-c2`, exact, round 16); a separating contact, `c = +1` then `c = -1`, at planar speed about 0.8, equal models (`mcr13-r16-sep-a`) and unequal models 7 against 0 (`mcr13-r17-sep-m7-a`), exact; the purchased Ram-Booster pair in section 3 and the natural pair `fun-duel-contact-b` | verified (bounded: the listed two-car contacts; health exact, positions and velocities within 6e-8; round 18 re-runs of `mcr13-r16-sep-a` and `mcr13-r17-sep-m7-a` reproduce the stored compares) | Live race with the pass not captured: the viewer runs it by default in Fun sandbox sessions (round 17), but a solo car has no pair and the only second live car is the QA fixture. A separating contact at speed 1.95 is observed and replayed within 7.6e-8 ([round 19](MCR-13-ROUND19-CONTACT.md)); the same pair with a prepared Ram-Booster source flag also matches (round 20). Higher speeds, other models and natural boosted separating contacts remain open. Three or more cars are not observed. The spark (`FUN_00443fc0`, key 368) is not observed as sound. `mcr13-moving-contact-b` is now re-compared with the car-to-car step: both moving model-0 cars lose 7 health at tick 569, and health matches across 202 rows; position and velocity differ by at most 3e-8 (`mcr13-moving-contact-r19/pair_compare.json`, round 19). The `+0xaa8` term is the nominal speed, not a mass (name kept in the API). Round 20: the natural car-to-car contact `mcr13-mine-natural-a` matches natively through tick 627 (including the 584 contact and every `collision_compare.py` call); from tick 628 the full-run replay diverges, with a suspected course-boundary contact as the extra source (open, not fixed). |
| Rear contact against a non-deployer | Rear object pass (static) | `FunRearMineWorld::contact_pass`, deployer attribution | `fun-rear-contact`, `combat-scenario` (every active participant), `fun-rear-pair-local-asset` | direct observation (five contacts, section 2: standard mine, oil, glue, EMP mine, cluster fragments by expiry), each native-exact | verified (bounded: one non-owner contact per item, scripted P1, stationary or scripted) | Prepared shielded EMP-mine contact on a moving car matches in round 40; moving glue and fragment hits remain uncaptured. |
| Hosted-participant damage (native fixtures) | None (native design, not an Original feature) | `FunExtraFrontHost` in `include/mcr/simulation/fun_participant_combat.hpp` (own front world, trigger, equipment and rear sampler per car; optional scripted drive via `drive_script`); pass in `fun_vehicle_collision_pass.hpp`; drive loop `src/app/native_original_drive_loop.cpp` | `fun-participant-combat`, `fun-vehicle-collision-pass` | native-only | missing (no Original counterpart) | Scripted fire, rear and drive levels only; no AI. Hosted hits are wired to `on_extra_front_hits`; hosted terrain expiries are emitted as cues (round 11). The loop's own call order is build-checked only (section 8). |

## 7. Coverage by GOAL section 18 dimension

| GOAL dimension | Requirement | Status | Where |
| --- | --- | --- | --- |
| Front weapons | All 9 | verified (bounded) for 8 of 9 weapons and the fragments (MG, Homing, Missile, Laser, Swarmer, EMP-Missile, Quantumtorpedo, Disruptor); partial for Plasma (vehicle contact and slope-wall paths sampled, exact edge identity open) | Section 1 |
| Rear equipment | All 5 | verified (bounded) for all five, non-owner and moving-target contacts in rounds 19–20. Full-pool expiry remains open | Section 2 |
| Special equipment | All 4 | verified (bounded) for Ram-Booster, Active armor, Nitro (model 7 at baseline and model 4 at engine level 3) and Jumpjets (model 0, level 0; launch from rest and while moving on flat ground, one ramp launch in round 17); stationary, one moving flat-ground landing and one prepared uphill landing match; one prepared downhill landing also matches; other models, levels and slope geometries not checked | Section 3 |
| Vehicle upgrades | Engine, tires, armor | verified (bounded) for the parameter values at tick 504 and for driving from rest, straight and curve, on model 0 at engines 0, 3, 5 and tires 0, 2, 4, 5 (`MCR-13-UPGRADE-DRIVE-PARITY.md`, max error 2.5e-6); all 8 models 0–7 at levels 5/5/5 (`mcr13-r216-m0-555-a` for model 0 over 1200 ticks with barrier impacts, max 2.6e-6; round 20 for models 1–7 over 900 ticks, worst 8.0e-7); world-49 course oil with Tire level 5 (`mcr13-c49-oil-t5-a`, max 1.7e-8 over 201 ticks) and Glue with Tire level 5 (`mcr13-r214-glue-t5-a`, 700 ticks bit-exact); R222–224 cover a model-0 slope reversal, terminal speed and reverse into a barrier. Other level combinations remain open | Section 4 |
| Vehicle models | All 8 | parameter values verified (bounded) on all 8 models at purchased levels (models 4 and 6 at 2/4/1 and 4/1/3; model 4 also in Time Trial); 5/5/5 driving sampled on all eight models | Section 4 |
| Upgrade levels | 0-5 | formula covers 0-5 exhaustively; runtime levels 1 through 5 in each category (parameter values at tick 504) | Section 4 |
| Projectile targets | None, one, multiple, protected, moving | none, one (parked and moving, Homing; moving P1 for EMP-Missile, Swarmer and Disruptor, round 19), protected and multi-shot parked (Disruptor, three cars): verified (bounded). two moving opponents observed for Homing and Disruptor | Sections 1, 6 |
| Geometry | Flat, slopes, ramps, walls, layered terrain | flat: verified (bounded). slopes, ramps, crest and lateral bank: verified (bounded) for the listed Missile and Quantumtorpedo runs and the Plasma runs; Plasma slope-wall reflection at 519 and 521 and closed-gate passage on the plateau are observed ([slope firing](MCR-13-SLOPE-FIRING.md)). walls: partial (world 43 ramp walls; the course-edge removal). layered terrain: partial (course-10 bridge deck verified, bounded, for Plasma and Quantumtorpedo: layer switch at tick 607 and deck-wall reflections, [MCR-13-LAYERED-TERRAIN.md](MCR-13-LAYERED-TERRAIN.md); world-40 overpass missing, not on any route) | `MCR-13-TERRAIN-SLOPE-MATRIX.md`, `MCR-13-TERRAIN-COVERAGE.md` |
| Projectile outcomes | Flight, impact, reflection, expiration, penetration | flight: verified (bounded). impact: verified for the parked-car and edge cases of MG, Laser, Missile, Disruptor, EMP-Missile, Swarmer; Plasma vehicle impact observed (rounds 12, 13 and 15). Impact visuals: the Missile vehicle-hit explosion is captured and drawn natively (`MCR-13-PROJECTILE-IMPACT-SLOTS.md`); the vehicle-hit visuals of IDs 1, 2, 5, 7, 8 and 9 are static ports without captures; ID 0 and the terrain-hit visuals are not implemented. reflection: verified for Quantumtorpedo (wall) and Plasma (five bounces, world 41); fragments reflect in the prepared run. expiration: verified for ground, edge and lifetime reasons on the stored captures (round 10, five captures); cluster expiry 612. penetration: verified (bounded, parked cars: Disruptor through two and three aligned cars); moving second vehicle not captured. | Section 1 |
| Damage | Direct, self, environmental, vehicle collision | partial (section 6): direct, rear-contact and vehicle collision verified (bounded); R225 and R228 self contact verified within the recorded windows, environmental coverage partial | Section 6 |
| Equipment lifecycle | Install, activate, consume, refill, reset | partial: install and purchase counts static-verified and observed for mine, oil, glue, EMP mine, cluster, Ram-Booster and Active armor flags; R226 matches purchased protection 1 to 0 to 1 on contact, natural depleted and full pickups in section 5; reset in `fun-session-lifecycle` | Sections 2, 3, 5 |
| Gameplay integration | Normal solo session plus controlled multi-vehicle fixtures | solo: partial (owner-aware code; bounded runtime smokes; frontend smoke covers the drive loop). controlled fixtures: native-only (`fun-participant-combat`, `combat-scenario`), default-off | Section 8 |

## 8. Gameplay integration and default-off checks

- **Normal solo session.** The local human is participant 0 through the
  owner-aware code (`fun-session-lifecycle`, `combat-scenario`). The Fun frontend
  smoke matrix launches the SDL loop in Xvfb for three modes and eleven tracks.
- **Combat cues (round 11).** The drive loop emits the owner's terrain impacts (ground,
  edge, and the weapon-6 lifetime event) after each front update and the hosted cars'
  terrain impacts after their step, through `simulation::emit_terrain_expiry_cues`. The
  viewer routes them with `simulation::route_cue_events` and plays the key from
  `audio::terrain_impact_sound_for_expiry`. The cues are read-only: a sink changes no
  gameplay result (`fun-participant-combat`, `test_scenario_terrain_cue_sink_is_read_only`).
  This checks request routing. Audible playback remains unverified.
- **Latch and pickups.** The low-health latch is created in the Fun drive loop
  (`fun_low_health`) and passed to the refill pickup. Its countdown, cosmetic draws and particle ring are modelled; the local and controlled-target plume is rendered with bounded in-game comparison ([round 123](MCR-13-LASER-PRESENTATION.md#in-game-plume-rendering-round-123)), while broad draw order and pixel parity remain open. `fun-low-health-latch` tests the Armor Up pickup on a synthetic course.
- **Input.** `map_drive_keys_to_original_input` now delegates to
  `original_input_from_drive_keys` (`include/mcr/simulation/original_physics.hpp`), which the
  `original-physics` test checks for each key, the opposite-key cancellation and the reverse sign.
- **Hosted fixtures stay off by default.** `NativeOriginalDriveLoopOptions::extra_front_participants`
  is empty by default. The drive loop throws if hosted specs are given
  without a Fun session and Fun equipment. `fun-participant-combat`
  (`test_default_session_is_unchanged`) checks that the layout validator
  rejects a participant count that does not match the hosted count, and that
  an empty host adds no targets, rear objects, clusters or respawns.
- **Enabled fixture against the local car.** `fun-participant-combat`
  (`test_hosted_shot_damages_local_and_credits_shooter`,
  `test_hosted_protection_and_emp_on_local`, `test_hosted_rear_mine_damages_local`)
  checks hosted MG damage, lethal kill credit, protection blocking with no
  attribution, EMP on unprotected and protected cars, and the hosted standard
  mine. `test_local_shot_hits_hosted_and_credits_owner` checks the reverse
  direction and the 120-update respawn.
- **Equivalence with the production reference.** `test_host_matches_combat_scenario`
  checks that the hosted pipeline gives the same hit count, health loss and
  attribution as `CombatScenario` for the same MG fixture.
- **Non-owner kill in `CombatScenario`.** `combat-scenario` checks a
  participant-1 Missile that kills participant 0: the destruction is credited
  to participant 1, and the protected case attributes nothing.
- **Opt-in car-to-car pass in the Fun loop.** `fun_vehicle_collisions` is off in the drive-loop options by default; the race viewer sets it in every Fun sandbox session with equipment (round 17, including the QA fixture; `MCR_FUN_VEHICLE_COLLISIONS=0` turns it off), and the loop throws if it is enabled without a Fun session, equipment and valid collision inputs. `fun-vehicle-collision-pass` drives the same pass and hosted functions the loop calls, in the loop's order (respawn, hosted physics, pair pass, rear, front, destruction); the loop itself needs an SDL window and is covered by the build and code review only.
- **Drive loop.** The native smoke exercises frontend selection and frame production.
  The owner and scripted participants use the same destruction penalty path.
  A controlled target is enabled explicitly for the two-car kill smoke.
  A precise Original comparison of a live boosted collision remains open.

## 9. Why the selected cases are sufficient (GOAL section 11)

GOAL section 11 says an acceptance matrix must explain why its selected
cases are sufficient. The selection here is:

- **Discrete upgrade formulas: exhaustive.** Every model (8), every category
  (motor, tire, armor) and every level (0-5) is checked against the golden
  table in `original-upgrade-formula`. This follows section 11's rule to
  verify discrete formulas exhaustively.
- **Runtime parameters: boundary and mixed samples.** Level 5 in each category, the mixed
  2/3/5 and 5/2/3 loadouts, the level-1 baseline, and every model at purchased levels
  (twelve runs). This follows section 11's rule to verify boundaries and pairwise
  interactions, but it does **not** cover all levels in dynamics.
- **Projectiles.** Separate the world-43 near-boundary flight checks from
  wall reflection, terrain contact and moving targets. R219 exercises concurrent
  shooters and R220 covers a fragment reflected from a wall into a moving car.
  The three-car Disruptor trace covers two moving targets through tick 649.
- **Steering and upgrades.** The twelve parameter runs stop at 504. Separate
  [driving traces](MCR-13-UPGRADE-DRIVE-PARITY.md) cover all eight models at
  5/5/5, model-0 curves and braking, slope reversal, terminal speed, reverse
  into a barrier, and level-5 tire interactions with oil and glue. Driver 2
  fires in R219. Driver-2 right steering and rear input remain unsampled.
- **Damage.** R225 and R228 bracket the strict negative-health threshold.
  The control and R228 span destruction through activation. The signed
  counter, cause and score are compared independently of health.

## 10. Remaining acceptance limits

- **Terrain.** The [terrain matrix](MCR-13-TERRAIN-SLOPE-MATRIX.md) counts
  109 observed cells out of 120. The [world-40 route](MCR-13-LAYERED-TERRAIN.md)
  crashes at `0x44c75e` before the pose is applied (ten cells). Airborne rear
  deployment is gated at `0x40b16e` (one cell). A course-10 deck and its
  walls are sampled separately. The D1 edge-height operand, broader Plasma
  slope-wall combinations and exact contact identity remain unverified.
- **Object lifetime.** [Pool tests](MCR-13-REAR-POOL-LIMITS.md) cover prepared
  allocator outcomes and mixed object order. Natural saturation and fragment
  expiry with a full pool are still open. A reflected moving-target hit in
  R220 does not test saturation.
- **Damage and equipment.** The barrier cutoff has an instruction check
  and a measured signed clock, but no strike exactly on the boundary.
  Higher-speed boosted separating contacts and interactions among equipped
  upgrades, airborne vehicles and damage need further differential cases.
- **Presentation.** Sampled viewport comparisons, including the
  [EMP encounter](MCR-13-FULLFRAME-VIEWPORT.md), and sound requests cover
  selected ticks. Audible mix, every collision spark, variant and effect
  ordering remain open. Hazard loop 417 is distinct from a contact request.
- **Scope.** Broader lap guards, theme-5 arming, live local second-player
  controls and the separate solo course-24 drift remain outside the
  measured cases. The [deviation register](../../docs/DEVIATIONS.md)
  distinguishes deliberate implementation differences.

GOAL section 22 remains open. The checklist below states the tested scope.

## 11. Verification run for this matrix

The [nine-run check](MCR-13-DAMAGE-HANDLING-EFFECTS.md) compares 2,092
coordinator updates across nine encounters. R225 has no rear samples past
tick 640. The [R229 armor comparison](MCR-13-UPGRADE-DRIVE-PARITY.md#r229-purchased-armor-and-respawn-on-world-46)
adds two 420-tick windows for the solo driver, for 2,932 ticks in 11 runs. See [HANDOFF](../../docs/HANDOFF.md)
for the build, asset, Python and frontend results.
The following entries describe the earlier runs.

- Round 10 (2026-12-08): `ctest --preset dev` 100% of 100 executed and `ctest --preset core` 100% of 97 executed, with `-E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local"`; `check_docs.py` passes; the audit is regenerated and `--check` passes.
- Round 11 (2026-12-08, no Wine, Xvfb or GUI): the stored comparison outputs were re-read for every row in this matrix (section 13 lists the status changes). Terrain cue wiring tests: `combat-cues` (routing with a recording consumer, playable keys) and `fun-participant-combat` (`test_scenario_terrain_cue_sink_is_read_only`, sink read-only). `ctest --preset dev` passes 99 of 99 and `ctest --preset core` passes 96 of 96 with `-E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local|viewer"` (one asset-gated test skipped in each; `msd-local-asset` disabled in core). `check_docs.py` passes and the audit is regenerated; `--check` passes. The round-11 validation table is in `MCR-13-PR-DESCRIPTION.md`.
- **Not run in rounds 10 and 11:** the 33-session frontend smoke matrix, any Wine or Xvfb session, and any live race with the Fun car-to-car pass or the terrain cue sink enabled. The SDL drive loop has no headless execution.

## 12. GOAL section 22 checklist

Each row maps one acceptance bullet to evidence. A bounded result applies only to the named cases.
`met` means the bullet is satisfied for the stated scope. `partial` means some cases are
verified and the bullet is not satisfied. `open` means no bounded verification exists yet.

| GOAL 22 bullet | Rows | Tests and evidence | Status |
| --- | --- | --- | --- |
| **Front weapons** | | | |
| All nine weapons are implemented | Section 1, IDs 0-8 and 9 | `combat-scenario`, `fun-projectile-owner`, `fun-mode-session`, `combat-cues` | met |
| Their firing behavior matches the original | Section 1 | MG sustained cadence, Swarmer volley, R219 simultaneous shooters and the per-ID launches in section 1 | verified (bounded to the recorded purchases and holds) |
| Their movement and acceleration match | Section 1, rows 2, 3, 7 | Worlds 41–43 and 47, Plasma vehicle hits in rounds 12–15, R219 turn at 533 and world-43 near-boundary samples | verified (bounded to the listed flight segments) |
| Their interactions with slopes and course boundaries match | Section 1; `MCR-13-TERRAIN-SLOPE-MATRIX.md` | 109 observed cells, including all nine world-43 near-boundary flights. Course-10 bridge and wall traces | partial (world 40 blocked, D1 operand static, broader Plasma slope contacts open) |
| Their reflections and expiration match | Section 1, rows 2, 7 | Plasma ground and bank contacts, Quantumtorpedo wall at 569, reflected fragment into moving target in R220 | partial (remaining slope-wall cases and full-pool expiry) |
| Their target interactions match | Section 1, rows 1, 8 | Homing against two moving cars and R219 post-kill steering, Disruptor penetration and Plasma moving hits | verified (bounded to named layouts and participant counts) |
| Persistent projectiles handle multiple participants correctly | Section 1, row 8 | `mcr13-three-disruptor-diag-b`: P1 and P2 hit by one Disruptor, P0 untouched; `mcr13-three-disruptor-moving-a`: P1 and P2 moving, both penetrated (4.93e-9, exact through tick 649) | verified (bounded: two parked and two moving targets) |
| Damage and attribution match | Sections 1, 6 | R20, R219, R225, R228 and R229, the 402-tick control, `fun-object-pass` and `fun-rear-pair-local-asset` | partial (clock and cause match through respawn, mixed hazard source and barrier cutoff need Original strikes) |
| The relevant original effects and feedback are present | Sections 1, 8; `MCR-13-COMBAT-PRESENTATION.md` | Visual comparisons and cue logs in section 8 and [full viewport evidence](MCR-13-FULLFRAME-VIEWPORT.md) | partial (audible playback, sparks and scene ordering) |
| **Rear equipment** | | | |
| All five rear items are functional | Section 2 | one non-owner contact per item (`mcr13-*-m4-rear-*`, `mcr13-cluster-m6-rear-a`) | met (for the contacts observed) |
| Placement and contact behavior match | Section 2 | Section 2 non-owner contacts, R221 own mine and R225/R228 own Clustermine | verified (bounded to the observed models, poses and terrain) |
| Persistent effects match | Section 2 rows 1-3 | oil recovery 180, glue flag, EMP counter 360 | verified (bounded to oil recovery, glue and EMP timer windows in section 2) |
| Moving-target interactions work | Section 2; Section 6 | Homing vs moving P1; round 19 moving P1 for EMP-Missile, Swarmer, Disruptor, glue and cluster fragments; round 20 moving P1 for mine, oil and EMP mine (`MCR-13-MOVING-TARGET-PILOTS.md`) | verified (bounded to moving P1, plus owner returns in R221, R225 and R228) |
| Clustermine fragmentation matches | Section 2 row 4; Section 1 row 9 | Eight fragments after natural expiry, parked and moving hits, wall-reflected moving hit in R220 | partial (expiry with a full pool remains unobserved) |
| Expiration and cleanup match | Section 2 | `fun-rear-pool`, `fun-course-objects`, `fun-course-objects-local-asset`; prepared original full-pool allocator sequence | partial (full-pool expiry and natural saturation unobserved; course records alone cannot saturate the pool) |
| **Special equipment** | | | |
| Ram-Booster has correct original collision behavior | Section 3 | `mcr13-ram-buy-m4-a` vs control (health exact, 3.0e-8); `mcr13-r213-ram-sep-a` (`c > 0` separating contact, P1 60->49, 211 rows exact, max XY 2.5e-8) | partial (purchased approach and separating contacts matched; live race with the pass and spark open) |
| Active armor has correct protection behavior | Section 3 | `mcr13-p1-armor-m2-a` (Missile, exact); `mcr13-r41-purchased-armor-emp-a` (EMP-Missile, exact); `mcr13-p1-armor-mine-b` (Standard mine, exact); `mcr13-p1-armor-ram-a` (Ram-Booster collision, exact); `mcr13-r226-ammo-armor-b` (Ammo Up refill `0 -> 1` at tick 650) | verified (bounded: Missile, EMP-Missile, Standard mine, Ram-Booster collision, Ammo Up refill) |
| Nitro has correct acceleration and duration | Section 3 | round 15 `mcr13-r15-nitro-space-b` (model 7, positions within 2.3e-7); pass V5 `mcr13-v5-nitro-m4-e3-b` (model 4, level 3, positions within 9e-7, speed 2.786 at 550 against 1.727 unboosted); round-12 raw absent | verified (bounded: model 7 at level 0, model 4 at level 3) |
| Jumpjets have correct launch and airborne behavior | Section 3 | rounds 15 to 17: `mcr13-r15-jump-space-a` (stationary, z within 1.7e-9), `mcr13-r16-jump-move-b` (moving, flat), `mcr13-r17-jump-slope-a` (ramp, world 47); stored `drive_compare.json` | verified (bounded: model 0, levels 0; stationary and one moving flat-ground arc, plus one uphill and one downhill landing; other configurations open) |
| Their interactions with damage, terrain and other equipment match | Sections 3, 6 | R226 Missile protection and refill, R212 mine and Ram protection, EMP-disabled Nitro and ramp launches | partial (combined airborne damage and broader purchased loadouts) |
| **Vehicle upgrades** | | | |
| All eight models are supported | Section 4 | `original-upgrade-formula`, twelve parameter runs and driving at 5/5/5 on models 0–7 | met for the sampled driving configurations |
| All available upgrade levels are correctly interpreted | Section 4 | Golden table levels 0–5 for all models and runtime levels 1–5 per category | met for formulas and sampled runtime values |
| Motor effects match | Section 4 | Model 0 at levels 0, 3 and 5, 5/5/5 runs for models 1–7, terminal speed R223 | verified (bounded to acceleration and sampled speed windows) |
| Tire/traction effects match | Section 4 | Model-0 steering/braking at levels 0, 2, 4, 5, course oil and R214 glue at tire level 5 | verified (bounded to sampled curves, oil and glue) |
| Armor effects match | Section 4 | Maximum health in twelve runs, three barrier contacts at level 5, R225/R228 at base level, R229 upgraded Micro destruction and respawn | verified (bounded to those models, levels and contacts) |
| The actual driving physics reflects purchased upgrades | Section 4 | model 0 driving from rest (engines 0, 3, 5), steering/braking (tires 0, 2, 4, 5), armor-5 barrier health, and 5/5/5 over 1200 ticks (`mcr13-r216-m0-555-a`); models 1–7 at 5/5/5 over 900 ticks; world-47 ramp 5/5/5 (`mcr13-r218-ramp-555-a`), slope brake/reverse (`mcr13-r222-slope-reverse-a`), top-speed terminal (`mcr13-r223-topspeed-a`), reverse into barrier (`mcr13-r224-rev-barrier-b`); Tire-5 oil (`mcr13-c49-oil-t5-a`) and Tire-5 glue (`mcr13-r214-glue-t5-a`) | verified (bounded: all 8 models 0–7 at 5/5/5, ramp, slope brake/reverse, top speed, reverse barrier, Tire-5 oil and glue) |
| **Integration** | | | |
| The garage transfers the correct equipment to gameplay | Sections 2-4 | `fun-garage-transfer`; purchased runs (upgrade levels, charges, Ram-Booster and armor flags) | met for the observed purchases |
| Ammunition and pickup behavior match | Section 5 | Ammo Up natural depleted and full drive-overs, prepared purchased Laser contact (round 38, [MCR-13-PICKUP-REPLACEMENT.md](MCR-13-PICKUP-REPLACEMENT.md)); Armor Up natural 38 to 60 and prepared 20 to 60 (round 37); seven replacement placements bit-exact natively; CTF and Keep flag cue (key 421) static and native (round 16) and in one natural run; flag and static course records share the rear/pickup contact pass (rounds 209-210, `fun-object-pass`, section 22); the Time Trial pickup skip is a predicate that the native Fun session cannot reach; the cue tick is now the car tick (observed in one natural run at tick 2540; audible playback not captured) | verified (bounded to the named contacts, including R226 protection refill) |
| Normal gameplay invokes the verified systems | Section 8 | Fun frontend smoke, purchase and controlled combat fixtures, section 8 | partial (a live boosted pair collision lacks a matched Original comparison) |
| Controlled targets exercise multi-vehicle combat without AI | Section 6, hosted | `fun-participant-combat`, `fun-vehicle-collision-pass` | met (native-only; not Original evidence) |
| No combat fixture is accidentally enabled in normal gameplay | Section 8 | `test_default_session_is_unchanged`; the viewer sets only the car-to-car pass (on in Fun sandbox sessions; a solo car has no pair) and not the hosted or live-fire options | met |
| Existing Fun Modes and Time Trial remain functional | Section 8 | Both CTest presets, Time Trial tests and the 33-session Fun frontend smoke | met within the regression and smoke scope |
| **Evidence** | | | |
| Every major weapon or item has original evidence | Sections 1-5 | Sections 1–5 and [equipment inventory](MCR-13-EQUIPMENT-INVENTORY.md) | met for evidence presence |
| Original/native comparisons exist for important mechanics | Sections 1-6 | Stored per-run comparisons, nine damage replays and C++ regressions | met for the listed cases |
| Each weapon has complete lifecycle coverage | Section 1 | Flight, consumption, impacts and expiry in section 1 and presentation notes | partial (presentation and full-pool conditions) |
| Every material discrepancy is resolved or identified as a blocker | Section 10 | Section 10, the terrain matrix and the deviation register | met for tracking. Remaining blockers still apply |
| The matrix distinguishes direct observation, prepared, static and inference | Section 1-6 evidence columns | evidence classes above | met |

## 13. Round 11 status changes

- Upgraded to verified (bounded): Homing, Swarmer, Quantumtorpedo (from divergent; D-32 is fixed), Cluster fragment, Ram-Booster, Active armor, Steering left and right, Throttle, the five rear items, the rear-contact damage path, and the upgrade parameter values (Motor, Tire, Armor).
- Downgraded to partial, because the raw run is not in this checkout: Nitro and Jumpjets (round 10 listed them as verified (bounded) from the MCR-12 notes).
- Corrected (text, not status): Swarmer and EMP-Missile fire cues (D-25) are wired from the static table, not missing; D-27 is resolved; the Plasma crest run (`mcr13-t-w47-plasma-crest-a`) is in the evidence; the reverse and brake row carries the measured course-24 divergence.
- Terrain impact cues (ground, edge, weapon-6 lifetime) are emitted by the live drive loop and played by the viewer (round 11). The audible result is not observed.

## Sources

- [MCR-13 combat and equipment inventory](MCR-13-EQUIPMENT-INVENTORY.md)
- [MCR-13 damage handling and effects](MCR-13-DAMAGE-HANDLING-EFFECTS.md)
- [MCR-13 rear contact and vehicle collision](MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md)
- [MCR-13 car collision and Ram-Booster](MCR-13-CAR-COLLISION-RAM-BOOSTER.md)
- [MCR-13 upgrade formulas](MCR-13-UPGRADE-FORMULAS.md)
- [MCR-13 equipment capacity and Armor Up latch](MCR-13-EQUIPMENT-CAPACITY.md)
- [MCR-13 two-car replay steering](MCR-13-PAIR-REPLAY-STEERING.md)
- [MCR-13 terrain and slope matrix](MCR-13-TERRAIN-SLOPE-MATRIX.md)
- [MCR-13 terrain coverage](MCR-13-TERRAIN-COVERAGE.md)
- [MCR-13 combat presentation](MCR-13-COMBAT-PRESENTATION.md)
- [MCR-13 PR evidence package](MCR-13-PR-EVIDENCE.md)
- [MCR-13 PR description (draft)](MCR-13-PR-DESCRIPTION.md)
- [Fun mode rules (static and natural runs)](FUN-MODE-RULE-STATIC.md)
- [Project handoff](../../docs/HANDOFF.md)
- [Deviations](../../docs/DEVIATIONS.md)
- [Fidelity comparison boundaries](../../docs/COMPARISON.md)

## Round 11 addendum (evidence notes, 2026-12-08)

Evidence added in round 11; status wording above is unchanged by this section.

- **Active armor (section 3), P1 by garage purchase:** the armored P1 absorbs the Missile at 530 (protection 1 to 0,
  health held at 80) and takes 40 at 650. The unarmored P1 control (`mcr13-r11-p1-control-gated-a`) takes 40 at 530. The
  native replay is exact on both (health, protection and the P0 rows). Source: [QA-HARNESS round 11](../../docs/QA-HARNESS.md#result-2-p1-unarmored-control-task-2).
- **Steering, driver 2 (section 4 and the three-driver row):** right steer with throttle is observed for driver 2
  (`mcr13-r11-p2-missile-a`, forward x-component 0.0153 at tick 510), native exact to 2.8e-11. Driver 2's front key (U)
  fires a Missile and its rear key (O) drops an Oil (`mcr13-r11-p2-oil-rear-c`, deployer 2 at tick 540); both are
  observed in the Original and are not modelled by the native replay (the driver-2 shot and rear object are Original-only).
- **Three-driver purchases:** driver 2 installs a Missile and an Oil through the garage route (the Micro has no Glue slot;
  the Glue attempt did not register).
- **World 40 (bridge and overpass rows):** no menu route reaches it. A 2026-12-11 attempt through the QA course override (resource 40) did not apply its pose ([MCR-13-LAYERED-TERRAIN.md](MCR-13-LAYERED-TERRAIN.md) section 6). Still open; see [MCR-13 terrain coverage, round 11](MCR-13-TERRAIN-COVERAGE.md#round-11-addendum-world-40-reachability-and-the-terrain-rows-2026-12-08).
- **Launch reliability (tooling, not a parity row):** readiness-gated clicks reached the race in all five gated launches of
  this round (see QA-HARNESS round 11).


## Round 12 addendum (evidence notes, 2026-12-08)

- **Plasma vehicle hit (section 1, row 2):** observed once (`mcr13-plasma-veh-a`): P1 60 to 30 at tick 517 from a
  Plasma bought by P0 (garage cell 4, runtime ID 2, Micro), P0 unhurt, native exact (health and positions on every tick,
  projectiles within 4.8e-9, no count mismatch). The vehicle-hit lifecycle now has one bounded case; a moving target,
  a second hit, reflection off a car and the fire and impact sounds stay open. Source: [QA-HARNESS round 12](../../docs/QA-HARNESS.md#result-a-plasma-against-a-parked-car-observed-native-compared).
- **Car-to-car collision (section 6, vehicle collision):** one moving-target contact observed (`mcr13-moving-contact-b`,
  head-on, both cars 60 to 53 at tick 569). Native exact with `--collision`; without the step the replay diverges at that
  tick, so the car-to-car step is required. Still partial: one speed pair and symmetric damage; the `c > 0` branch, unequal
  masses, the spark, and a live Fun race with the pass enabled are open.
- **Environmental damage (section 6):** a course-edge contact at speed (flat world 41) is observed and native exact
  (`mcr13-upgrade-drive-m0-m3b`, 60 to 52 at 631, 52 to 50 at 662). The type-2 hazard (Fun world 46, four records) has no
  run: no route was found by the planner. Environmental damage stays partial.
- **Self damage (section 6):** no new run.
- **Vehicle upgrades, driving (section 4, "the actual driving physics reflects purchased upgrades"):** engine level 3 with
  a straight throttle run of 1100 ticks is observed and native exact (position within 1.6e-6, planar velocity within
  2.1e-6, health exact). The "level 0 diverges at tick 504" note was a control error (the Original was engine 3); the
  true level-0 capture matches natively (round 19, `MCR-13-UPGRADE-DRIVE-PARITY.md`). Round 19 supersedes this line for
  tire, armor, steering and braking on model 0.
- **Checklist (section 12):** Plasma vehicle hit is met for one bounded case; car-to-car is partial (one contact); self
  and environmental damage stay partial; the upgrade driving item is partial (engine, straight throttle).

## Round 13 addendum (evidence notes, 2026-12-08)

Evidence added in round 13; status wording above is unchanged by this section.

- **Type-2 hazard (section 6, environmental and self damage):** observed on world 46 with a prepared approach pose (pass-over
  hit at tick 539, parked cadence at 499, 523 and 547). Each hit is 20 damage to the own participant (source 0), with a
  24-tick cooldown; the native replay is exact for the pass-over and matches the cadence. The sound enqueue carries id -1
  (no key) once per contact entry, not at cooldown re-hits. Source: [QA-HARNESS round 13](../../docs/QA-HARNESS.md#hazard-two-driver-upgrade-drive-and-moving-plasma-pilots-round-13-mcr-13-2026-12-08).
- **Car-to-car collision (section 6):** two more moving-target contacts with unequal models (Micro against model 2, both
  orders) at approach speeds, damage 5 and 3 (or 3 and 5), native exact with the car-to-car step. A parallel sideswipe made
  no contact. The `c > 0` separating branch is still not reached, and a live Fun race with the pass is not compared.
- **Upgrade driving (section 4, "the actual driving physics reflects purchased upgrades"):** tire level 3 with armor level
  3 (max health 60 to 120) driving a right-steer curve and a wall contact, with a reverse span after the contact: native
  exact over 680 ticks. Engine level 3 reproduces byte-identical under the readiness-gated route. Braking from a steady
  speed remains open.
- **Plasma (section 1, row 2):** one more vehicle hit (P1 60 to 30 at 517, against a P1 driving from tick 500), native exact.
  The target moves 0.035 units before impact; a fast moving target remains open.

## Round 15 addendum (evidence notes, 2026-12-08)

- **Plasma at a fast target (section 1, row 2):** `mcr13-r15-plasma-fast-e`. P1 drives forward from tick 500 and is at planar
  speed about 2.0 at tick 634 and 1.74 at 635, when Plasma hits it (60 to 30, the same tick in the native replay). With
  `--collision`, the native replay is exact on health and within 2e-7 on positions and velocities over 900 ticks; the
  projectile is within 4e-9. This closes the "fast moving target" gap for Plasma against one moving vehicle, not for other
  weapons. Without `--collision` the replay diverges at tick 664 (the car-to-car contact).
- **Car-to-car, separating contact (section 6):** `mcr13-r15-rearend-d1`. P1 drives forward from just ahead of a parked P0
  (both facing +y). The only contact is the setup overlap at tick 499, resolved with zero relative velocity, so every call is
  c = 0. The native replay (`--collision`) matches on every row (0.0). The `c > 0` branch is still not reached; the purchase
  runner's key spans (starting at tick 500) cannot set up a leader already moving away at the moment of overlap.
- **Specials (section 3):** Jumpjets (`mcr13-r15-jump-space-a`, model 0, stationary, SPACE 500 to 506): native z within
  1.7e-9, vz within 1.0e-8, live charge 1 to 0 at 504. Nitro (`mcr13-r15-nitro-space-b`, model 7, levels 0, SPACE 500 to 506):
  native positions and velocities within 2.3e-7 over 760 ticks, boost 504 to 671. Both rows move to verified (bounded).
- **EMP-latched press (section 3, Nitro row):** `mcr13-r15-emp-nitro-c2`. P0's Nitro press, held from tick 700, was latched
  during the EMP (527 to 887) and activated at tick 888, the first tick after the clear (Original). The native change that
  implements this is unit-tested; no native end-to-end replay of the case exists (`fun_pair_replay` cannot drive a P1 shooter).
- **Not reached:** `c > 0`; a live Fun race with the car-to-car pass; braking from a steady speed; Nitro and Jumpjets on other
  models, levels and terrain; a P1-shooter EMP replayed natively.

## Round 16 addendum (native, 2026-12-08)

Native-only round; no Wine run. Details: [MCR-13 round 16 native evidence](MCR-13-ROUND16-NATIVE.md).

- **EMP-latched press (section 3, Nitro row; section 1, row 6):** `fun_pair_replay` now drives a P1 shooter
  (`FUN_PAIR_P1_WEAPON`). The replay of `mcr13-r15-emp-nitro-c2` with `--collision` matches the Original on health,
  EMP counters (527 to 887), positions, the boost timer (888 to 1010, 512 rows) and the P1 projectile. The asset-free
  test `combat-emp-latched-special` covers the deferral and a released-press control.
- **Car-to-car (section 6):** one approach contact with a boosted car (tick 1000, `c = -1`), health exact with the pass.
  Still partial: `c > 0` is not reached and the live race is not compared.
- **Pickups (section 5):** the CTF and Keep flag (kind 23, key 421) is a new partial row. The static decode shows the
  contact branch enqueues key 421 unpositioned; `FunFlagWorld` reports the pickup and the live loop plays the key. No run
  in this checkout logs key 421, so it is not verified.
- **Not reached:** `c > 0`; a live Fun race with the car-to-car pass; audible playback of key 421; a moving EMP target;
  the EMP-latched press on other models, levels or terrain.

## Round 16 addendum (Wine pilots, 2026-12-08)

Pilot evidence from the QA harness; details and the failed launch are in [QA-HARNESS round 16](../../docs/QA-HARNESS.md#separating-contact-moving-jumpjets-and-the-emp-health-drops-round-16-mcr-13-2026-12-08).

- **Car-to-car, separating contact (section 6):** `c > 0` is now observed. `mcr13-r16-sep-a`: P1 drives from tick 480, P0 is posed
  behind it at 499. The Original gives `c = +1` for both victims at 499 (no damage; the stationary car leaves at about 0.78)
  and `c = -1` at 500 (P1 60 to 59). `fun_pair_compare --collision` is exact on health over 202 rows and within 1.5e-8 on
  velocity. Bounded: one separating call at planar speed about 0.8, one approach contact, stationary follower. Other speeds,
  masses and the live race stay open.
- **Environmental and car damage in the EMP runs (section 6):** the unexplained drops are explained. P0 80 to 77 at 755
  (`mcr13-r15-emp-nitro-c`) is a barrier impact with self source; native exact on 512 rows. P0 70 to 68 and P1 100 to 97 at
  1000 (`mcr13-r15-emp-nitro-c2`) is one car-to-car approach (`c = -1`) by a boosted P0; native exact with the P1 shooter,
  the P0 extra and `--collision`. No native change was needed.
- **Jumpjets (section 3):** `mcr13-r16-jump-move-b`: SPACE with throttle held at 534, planar speed 1.19. Native exact on x, y,
  velocity, z, vz and the charge over 620 ticks. The horizontal term `dot * sin(pitch)` is zero on this flat grid (vz is
  exactly 0.88 at the press), so horizontal motion is observed but its vertical contribution is not isolated. The row stays
  `verified (bounded)`; slopes and banked starts remain open. A first attempt (`mcr13-r16-jump-move-a`) lost the garage
  purchase to timing under load; it is recorded as a failed launch.
- **Nitro (section 3):** the EMP-latched press has a native end-to-end replay in the Original-side comparison (boost 888 to
  1010, timer exact over 512 rows), as summarised in the round-16 native addendum above.

## Round 17 addendum (native and audit, 2026-12-08)

Native-only round; no Wine. Details and the partial-row audit: [MCR-13 round 17 native evidence](MCR-13-ROUND17-NATIVE.md).
No row status changed this round.

- **Hazard loop 417 (section 6, environmental; section 12, effects present):** the Original loop log of
  `mcr13-r13-haz46-audio-a` gives the loop window 540 to 563 (24 ticks after the type-2 hit at 539), gain 255,
  pitch 1, looping. The native presenter reproduces it (`test_hazard_loop_matches_original_windows`). The parked run
  (`mcr13-r13-haz46-parked-a`) also matches: start 500, still playing at the end of its log (569). Reading the log
  flag `0x20` as "playing" is an inference.
- **Audio chain (section 5, key 421; section 12, effects present):** spark 368, tracked segment 362, terrain 382 and 397
  and flag 421 are checked from the emitter to the offline mixer (`combat-audio-playback`) and on the canonical DAT
  (`combat-audio-local-asset`). No Original record of these keys exists in the checkout, so no audible playback or
  Original enqueue is observed for them. The type-2 hazard contact enqueues no key (Original `id=-1`).
- **Car-to-car default (section 6, vehicle collision):** the race viewer now runs the pass in the QA stationary
  multi-car fixture by default (`fun_vehicle_collisions_requested`). `MCR_FUN_VEHICLE_COLLISIONS=0` restores the
  previous fixture baseline. Not captured live.
- **Corrections:** the Specials summary is 4 verified (it said 2 verified and 2 partial while the rows were verified);
  the Plasma vehicle hit is observed in three runs; `mcr13-moving-contact-b` has a stored compare without the
  car-to-car step (no health change at 569, the Original loses 7), so its exact result with the step has no stored
  artifact; the parked-hazard cadence compare is not exact (first mismatch 499, P0 difference 40).

## Round 17 addendum (Wine pilots and native compares, 2026-12-08)

Details: [QA-HARNESS round 17](../../docs/QA-HARNESS.md#unequal-model-separation-jumpjets-on-a-ramp-course-24-recapture-and-the-final-smoke-round-17-mcr-13-2026-12-08).

- **Car-to-car separating contact (`c > 0`), unequal models:** observed and native-compared for one pair (`mcr13-r17-sep-m7-a`:
  P0 model 7, P1 model 0, the round-16 geometry). `c = +1` for the victim at 499, `c = -1` at 500 for both, health exact
  on both cars, positions within 4.4e-9, velocities within 1.5e-8. The leader is at about 0.78 units/s at contact, so the
  higher-speed case stays open (QA-HARNESS round 17, blocker 1). The row "Vehicle collision (car to car)" keeps the
  same status: `c > 0` at speed is not observed.
- **Jumpjets on a slope (row "Jumpjets"):** observed and native-compared (`mcr13-r17-jump-slope-a`, world 47 ramp, pitch
  0.1655 rad, model 0, levels 0): the launch term `dot(forward, planar velocity) * sin(pitch) + 0.88` is verified at the
  press (residual -1.1e-8) and the 502-tick motion matches (z 9e-8, vz 2.9e-8, charge exact). Descent, landing and other
  models and levels remain unchecked.
- **Course-24 reverse-phase drift (`docs/DEVIATIONS.md`):** not reproduced in a fresh original capture of the same run
  (`batch-c24-m7-left_turn`, 360 ticks, raw pose within 4.9e-6); the earlier discrepancy is unexplained and cannot be
  re-measured from this checkout.
- **Final smoke:** 33 of 33 sessions PASS on the dev binary `740e628c...` (SHA-256 `740e628c58fec099937c39c0ad82b3f05894095727ef775d4e9145395bd71c4e`).
  The smoke is not a parity proof; no row status changes from it.

## Round 18 addendum (native and audit, 2026-12-08)

Native-only round; no Wine, Xvfb or original launch. Details and the partial-row audit:
[MCR-13 round 18 native evidence](MCR-13-ROUND18-NATIVE.md).

- **Status change (section 6, vehicle collision):** partial to verified (bounded). The stored pair compares with
  `--collision` (`mcr13-r13-unequal-b`, `mcr13-r15-emp-nitro-c2`, `mcr13-r16-sep-a`, `mcr13-r17-sep-m7-a`) are exact on
  health and within 6e-8 on positions and velocities. Round 18 re-ran `mcr13-r16-sep-a` and `mcr13-r17-sep-m7-a`
  from copies of their run directories with the current replay binary: both reproduce the stored outputs exactly.
  The live race, higher-speed separating contacts, the booster source on a separating contact, three or more cars and
  the spark sound remain open.
- **Stored comparisons regenerated (section 3, Jumpjets and Nitro):** the round-15 and round-16/17 drive compares had no
  stored output in this checkout. Round 18 ran `fun_drive_compare.py` on the existing `qa-io` data and stored each output
  as `drive_compare.json` in its run directory (ignored raw path): `mcr13-r15-jump-space-a`, `mcr13-r15-nitro-space-b`,
  `mcr13-r16-jump-move-b` and `mcr13-r17-jump-slope-a`. All four reproduce the numbers in the rows. The ramp run needs
  `--extra-id 0`; without it the compare does not install Jumpjets and diverges at the press (tick 798).
- **Jumpjets scope (section 3 row, section 7, section 12, section 10):** the moving launch on flat ground and the ramp
  launch are added to the bounded scope; the status is unchanged. Landing, descent and other models remain open.
- **Ram-Booster row (section 3, section 10, section 12):** `c > 0` is now described as observed at about 0.8 planar speed
  without the booster; the higher-speed case and the booster source on a separating contact stay open.
- **Summary:** the Damage paths row is 3 verified, 2 partial, 0 divergent, 1 missing. No other row changed status.
- **Follower probe:** `CombatScenario::probe_set_car_pose` and `FUN_PAIR_POSE_AT` are added (round 18 native). The
  higher-speed `c > 0` case is the intended use; no Original capture for it exists yet.

## Round 19 addendum (Wine pilots and native compares, 2026-12-10)

- **Moving-target pilots (section 1 rows 5, 6, 8, 9; section 2 rows 2 and 4):** one Original capture per scenario,
  native replay exact. Runs, ticks and worst errors are in [MCR-13-MOVING-TARGET-PILOTS.md](MCR-13-MOVING-TARGET-PILOTS.md):
  `mcr13-emp-moving-b` (hit at 541, 391 rows, projectile 4.9e-9), `mcr13-swarmer-moving-a` (hits at 536 to 538,
  402 rows, projectile 2.4e-7), `mcr13-disruptor-moving-a` (one penetration at 536, 397 rows, projectile 4.9e-9),
  `mcr13-glue-moving-a` (flag at 542, 142 rows, 9e-10), `mcr13-cluster-moving-a` (hits at 668 and 687, 302 rows,
  projectile 5e-9). `mcr13-emp-moving-a` is an exact miss.
- **Pinned tests:** five cases in `tests/fun/fun_rear_pair_asset_test.cpp` (ctest `fun-rear-pair-local-asset`) and the new
  `tests/fun/fun_upgrade_drive_asset_test.cpp` (ctest `fun-upgrade-drive-local-asset`). Both pass on the canonical DAT.
- **Specials (section 3):** no status change. The new captures (`mcr13-nitro-m4-e3-a`, `mcr13-jump-m3-e3-a`) lack
  `FUN_EXTRA_TRACE=1` and `FUN_EXTRA_DIK=0x39`, so the extra press most likely never reached the Original (inferred)
  and the Nitro and Jumpjets boost was not re-verified at that point. Superseded: with the DIK set, `mcr13-v5-nitro-m4-e3-b` and `mcr13-v5-jump-m3-e3-b` verify both boosts (bounded; scenario 5 of the moving-target note). Engine level 3 drives match exactly on model 4 and model 3
  when the replay presses no extra.
- **Status changes:** section 12 "Moving-target interactions work" moves from open to partial. The clustermine row
  keeps partial with narrower wording. The section 1 to 6 summary table counts are unchanged.

## Round 20 addendum (Wine captures and native compares, 2026-12-10 and 2026-12-11)

- **Upgrade driving, models 1 to 7 (section 4).** Seven garage-bought runs at engine, tire and armor level 5, 900 ticks,
  with throttle, steering both ways, braking and reverse. Each matches the Original on position, planar velocity and
  health with no first mismatch at 2e-5 (worst 8.0e-7, model 5). The snapshot's engine and tire levels are checked
  against the native dump, and the armor is now checked against the snapshot's max health (`+0x904`), not the `+0xac0`
  field, which reads 1 at every level. Pinned per model in `tests/fun/fun_upgrade_drive_asset_test.cpp`. Source:
  [MCR-13-UPGRADE-DRIVE-PARITY.md, models 1 to 7](MCR-13-UPGRADE-DRIVE-PARITY.md#models-1-to-7-at-levels-555-round-20).
- **Rear items with a moving P1 (section 2 rows 0, 1, 3; section 6).** Mine, oil and EMP mine each hit or touch a P1
  driving up at about 1.4 units/s: mine 60 to 30 at 541, oil with no damage and a speed drop from 1.43 to 1.13, EMP
  mine 60 to 50 at 541 with the EMP counter 360 from 541. Native exact over 142 rows each (positions within 2e-8,
  velocities within 4e-8, health and EMP fields equal). The mine's removal is not compared (no rear trace).
- **Natural contact (section 6, vehicle collision and rear contact).** Without preparation, P1 meets P0 by car to car
  contact at 584 instead of the mine. The native pass matches that contact and the next calls in the Original. The full
  replay then diverges at 628 (P0 loses 9 at 628 in the Original and 16 natively; the Original's P0 x velocity changes
  from 0.95 to -1.09 inside the tick, which no car-to-car call does). Round 21: the cause is the per-tick order
  (the boundary pass ran before the car-to-car pass). After the fix all 143 rows match (`MCR-13-NATURAL-CONTACT-ORDER.md`); the Fun drive loop uses the same order since round 21 (headless ordering test, not captured against the original).
- **Not run:** oil and glue contact with upgraded tires (GOAL section 11). The purchase runner has no tire route for P1.
- **Status changes:** none. The section 4 driving row stays verified (bounded) with a wider scope. The section 12
  moving-target row stays partial with a shorter open list. The vehicle-collision row keeps its verified (bounded)
  status for the listed two-car contacts and records the open natural-sequence divergence above.

## Pickup replacement addendum (2026-12-11)

- **Pickups (section 5).** Ammo Up and Armor Up move from partial to verified (bounded). Natural original drive-overs
  on world 41 cover a depleted Ammo Up refill (`0 -> 1` at tick 1011), a full-ammo Ammo Up with ammo unchanged (3178),
  and Armor Up restores from 38, 50, 53, 55 and 57 to 60. Each pickup plays its positional key (419 or 420) and one
  replacement (423). The CTF flag pickup (tick 2540) sets the carrier and plays key 421 in the same tick, with no RNG draw.
  Source: [MCR-13-PICKUP-REPLACEMENT.md](MCR-13-PICKUP-REPLACEMENT.md).
- **Replacement placement (`FUN_00422e00`).** The x87 path rounds weights `a` and `b` to float32, keeps `c` in extended
  precision, and stores the edge interpolants and the output at fixed float32 stages. The native placement now models
  this with `long double`. Seven captured replacements (three Ammo Up, four Armor Up) match bit-exact in x, y, RNG and
  draw count (`tests/fun/fun_pickup_replacement_asset_test.cpp`, CTest `fun-pickup-replacement-local-asset`). Before this
  model, x and y differed by 1 ULP. The MSVC `long double` is 64-bit, so the build on that compiler is not covered (D-40).
- **Remaining open.** Flag cue playback, destroyed or EMP-disabled pickup refusal (static only), full-health Armor Up,
  extra and rear slot refill, replacement Z, the proximity retry and the Ammo up! and Armor up! banner text.
- **Verification.** Dev preset: 130 tests, one skipped; core preset: 123 tests, two not run. The flag onset matches the
  native 0.05 contact radius (mirror check, not pinned).

## Round 211 addendum (2026-12-11)

- **Flag (section 5).** Moves from partial to verified (bounded). The contact radius is the flag definition radius 0.05 (dispatch row `+0x10`), the car extent `+0x7e0` (0.0453), and the 0.0892 of MCR-12 is the probe half-length `+0x80c`. The captured onset 2539/2540 and 2534 are pinned in `fun-flag-world` (asset-free). Source: [MCR-13-REAR-POOL-LIMITS.md section 23](MCR-13-REAR-POOL-LIMITS.md#23-course-hazard-oil-capture-flag-and-object-contact-formula-round-211).
- **Course oil (section 2).** One natural course oil (world 49, `mcr13-c49-oil-a`, no mine): contact tick 539 (recovery 0 to 180 in telemetry), key 411 at the record position in the same tick, P0 and P1 positions and velocities exact over 202 rows (`fun_pair_compare.py`, levels 0,0,0). Pinned: tick 538 outside, 539 inside.
- **Full-health Armor Up (section 5).** Tick 576 on the same run: health 60 unchanged, keys 420 and 423 in the same tick.
- **Type-2 hazard.** `mcr13-r13-haz46-audio-a` rerun on the current build: health and positions exact over 202 rows.
- **Not verified.** The same-tick course oil and rear mine case (not captured). The cue tick base `car.tick - 1` for course and refill cues: it runs only in the SDL viewer and no headless path reproduces it. Destroyed-car refusal and audible key 421 playback remain as before.
- **Verification.** Dev preset: 130 tests passed, one skipped (`native-race-projection-local-capture`, fixture absent). Core preset: 123 passed, the same skip, and `msd-local-asset` disabled. `fun-flag-world` includes the new pins. The preservation audit `--check` and `check_docs.py` were run after the edits.

## Full-viewport addendum (2026-12-11)

- **EMP Missile hit (sections 1 and 6, visual).** Both viewports of the prepared two-car encounter in `mcr13-r161-emp-impact-same-model` are compared at seven ticks (529 to 579). The P1 pre-HUD viewport matches exactly (0 of 140,800 RGB565 pixels) with the QA-only `MCR_QA_FUN_CAMERA_SUBJECT` diagnostic. The P0 post-HUD viewport matches outside three HUD boxes (`1ST`, `PTS`, target arrow; 2,136 pixels per tick, all inside them). The native pre-HUD capture omits HUD overlays. Status: bounded, one encounter, stationary target. See [MCR-13-FULLFRAME-VIEWPORT.md](MCR-13-FULLFRAME-VIEWPORT.md).
- **Nitro (section 3).** Not measured against native frames. The Original P1 view shows the flame in the expected area (2,131 and 3,878 pixels at ticks 520 and 560). The P0 view changes broadly with the moving car, so its flame is unverified. A matched native replay is needed.
- **Rear items (section 2).** Not attempted in this addendum.
- **Machine gun (weapon 0 row, visual).** `mcr13-v4-mg-line-c` against native fixtures at native = Original - 104. Round 4: the earlier tick-530 and tick-569 residuals came from the QA input script (the Laser pulls, not the held key), not the projectile model. With the controlled-fixture key fixed, P0 (scene) and P1 are 0 mismatches at 505, 530 and 569 (previously P1 0/45/177 and P0 scene 0/45/170). The Original has one live shot at 530, drawn in both viewports; the projectile replay matches the Original slots over 480 to 560. Status: exact for this one encounter; other encounters unmeasured ([MCR-13-FULLFRAME-VIEWPORT.md](MCR-13-FULLFRAME-VIEWPORT.md#round-4-machine-gun-input-script-fixed-and-the-olive-object-open)).
- **Standard Missile (weapon 3 row, visual).** `mcr13-v-missile-dump-a` at native = Original - 104 was the round-2 reference. Round 5 uses the current-shim capture `mcr13-r5-missile-olive-a`: P0 scene 0, 151 and 254 pixels at 531, 532 and 569, and P1 0, 151 and 254 (round 2: P1 275, 426 and 529). The olive P1 object did not reproduce under the current shim and is withdrawn; native draws nothing extra. The remaining residual is the target's darker body shading and white fireball core, present from the first hit (health 20); their causes are not established. Status: partial, one encounter ([MCR-13-FULLFRAME-VIEWPORT.md](MCR-13-FULLFRAME-VIEWPORT.md#round-5-reference-build-olive-object-laser-framing-and-post-kill-camera)).
- **Laser elimination (weapon 1 row, visual).** `mcr13-r5-laser-original-a` against the event-paired native kill fixture, with the QA-only `MCR_QA_FUN_TARGET_DROP=1` (target physics on) and `MCR_QA_FUN_CAMERA_SUBJECT=1` for P1. Round 5: P1 before the hit (510, 514) is exact (was 120,772 and 112,748 pixels); the hit tick 518 keeps 151 target pixels (P0 scene 151). The target falls from the prepared 0.04 m under native physics and matches the Original z track and hit timing. After the kill, P1 keeps 293 and 290 pixels at 600 and 605 (was 125,605 and 125,371); the P0 residual there is HUD text only. Residuals of 603 and 600 pixels at 590 and 595 are on the target body at health 20. Status: partial, one encounter; touchdown and the post-hit rise are not explained ([MCR-13-FULLFRAME-VIEWPORT.md](MCR-13-FULLFRAME-VIEWPORT.md#round-5-reference-build-olive-object-laser-framing-and-post-kill-camera)).
- **Verification (round 2).** The QA-only target paint rule (D-45) and the machine-gun pose change are default off. The default `fun_fullframe_compare.py --check` passes, and a fresh machine-gun P0 render is byte-identical to the retained one. Dev preset: 133 passed, one skipped (`native-race-projection-local-capture`, asset absent). Core preset: all passed (`msd-local-asset` disabled, the same skip). `check_docs.py` passes; the preservation audit `--check` reports the generated artifacts current.
- **Verification.** `fun_fullframe_compare.py --check` (CTest `fun-fullframe-emp-missile-local-capture`) passes against the retained local captures; the dev preset passes.

## Differential readiness additions

| Plan row | Class and scope | Outcome and control | Cached case |
| --- | --- | --- | --- |
| N1 | Input-only, two drivers, world 41, grid through 640 | First contact at 584, barrier at 628, separate no-contact control | `n1`, `n1-control` |
| N2 | Input-only, two drivers, world 41, grid through 640 or 850 | Swap first deployment, act together, then test a moving contact through P1 death at 648 and renewed control at 768 | `n2-p0`, `n2-p1`, `n2-both`, `n2-recovery` |
| E1 Ram-Booster | Input-only, two drivers, world 41, grid through 640 | P0 garage purchase, P1 health 36 versus 55 without it at 584 | `moving-ram`, `moving-ram-control` |
| E2 | Single-step, 1,728 normal-theme parameter configurations | Strict equality of six parameters at every model and level tuple including base and maximum | `e2` |
| E3 | Single-step, two drivers, 60 trials after 1, 39, 40 or 41 updates plus N2 from the grid | Timer +1/0/−1, zero and negative health, hazard and barrier, protection on/off, credit and recovery | `e3-branches`, `n2-recovery` |

See the [action and credit evidence](QA-STATE-ORACLE.md#two-driver-actions-and-recovery),
[upgrade evidence](QA-STATE-ORACLE.md#upgrade-arithmetic-in-isolation)
and [moving contact evidence](QA-STATE-ORACLE.md#moving-ram-booster-control).
Use the [suite commands](../../docs/QA-HARNESS.md#run-a-comparison-suite)
with one `--case` per name. These rows preserve the narrower scope of
the older prepared and garage-purchase results above.
