---
title: "MCR-13 Draft PR description (combat and equipment parity, round 11)"
summary: "Draft body for the MCR-13 Draft PR: implementation, original evidence, parity status (with the GOAL section 22 checklist), validation, storage and known gaps. Written from the repository state on branch feat/combat-equipment-parity; not pushed, no PR opened. Read it before opening or updating the PR body."
category: evidence
status: current
tags:
  - evidence
  - pr-handoff
  - combat
  - equipment
  - mcr-13
---

# MCR-13: combat and equipment parity (Draft PR body)

**Title (Conventional Commits):** `feat(combat): MCR-13 combat and equipment parity, round 11`

**Status of this draft.** Draft only. It does not claim full faithfulness: GOAL.md section 22
is not satisfied, and [MCR-13-PARITY-MATRIX.md](MCR-13-PARITY-MATRIX.md) section 12 gives the
bullet-by-bullet status. The branch is `feat/combat-equipment-parity`; the round-11 changes are
uncommitted in the working tree. No commit, push or PR has been made in this pass.

## Implementation

- **Terrain impact cues in the live drive loop (round 11).**
  - `src/app/native_original_drive_loop.cpp` emits the owner's terrain expiry events after each
    front update (ground and edge expiries, then the weapon-6 lifetime sweep) through
    `simulation::emit_terrain_expiry_cues`, and the hosted cars' events after their step, when
    `callbacks.on_fun_combat_cues` is set.
  - `src/simulation/combat_cues.cpp` and `include/mcr/simulation/combat_cues.hpp` add
    `sound_for_cue_event` (terrain events by expiry reason, other cues through `wired_sound_for`)
    and `route_cue_events`, which the viewer and the tests share.
  - `src/audio/combat_cues.cpp` adds `audio::combat_playable_keys()`. The race viewer
    (`src/app/native_race_viewer.cpp`) builds its preload list from it, so the terrain keys 382,
    397 and 400 are loaded (they were missing). The existing preload indices are unchanged.
  - The cue is on by default, like the other wired cues. It is read-only: a sink changes no
    gameplay result (tested).
- **Known caveat (weapon 6).** The emitter gives a lifetime terrain event (key 397) for every
  removed EMP-missile shot, including bound and vehicle-hit removals. The original's sweep for those
  removal paths is not decoded (DEVIATIONS D-34). Only the sound is affected.
- **Earlier round-10 work in this branch** (unchanged here): front projectile expiry reasons
  (`FunFrontProjectileWorld::expired()`), the muzzle-orientation timing (D-34), the stored-ground slot
  memory (D-27), the 53-bit edge arithmetic (D-28), the Swarmer hit predicate (D-29), the opt-in
  car-to-car pass (D-30, off by default), and the opt-in second local shooter (D-33, off by default).
- **Default-off items.** Hosted fixtures (`extra_front_participants`), the car-to-car pass
  (`fun_vehicle_collisions`) and the second local shooter (`local_fire_participant`) are off by
  default. The race viewer sets none of them outside its own Fun options.

## Original evidence (GOAL section 23 gallery)

Numeric comparisons, not screenshots (GOAL section 23: "do not rely solely on screenshots"). Each row
is a stored original run compared with the native replay of the same inputs. Tolerance: 2e-5 for the
`compare_summary.json` runs; the `pair_compare.json` runs report the max absolute difference per field.
Raw output lives under `analysis/raw/qa-harness/` (ignored, not committed).

| GOAL 23 item | Stored runs (directory names) | Result |
| --- | --- | --- |
| Plasma wall reflection and slope | `mcr13-w43-plasma`, `mcr13-t-w43-plasma-desc`, `mcr13-t-w41-plasma-bounce-a` | max 6e-8; five bounces on flat ground |
| Quantumtorpedo traversing a slope and reflecting | `mcr13-w43-quantum`, `mcr13-t-w43-quantum-bank` | wall reflection at tick 569; owner immunity exact on 597 ticks; max 1.2e-7 |
| Missile terrain following | `mcr13-t-w47-missile-descend-a`, `mcr13-t-w47-missile-crest-a`, `mcr13-t-w47-lateral-missile-a` | max 9e-8 |
| Homing following a moving target | `mcr13-homing-m4-mov-a` | moving P1 hit at tick 537, exact (max 4.4e-16) |
| Disruptor through multiple vehicles | `mcr13-three-disruptor-diag-b` | P1 and P2 hit by one projectile, P0 untouched; exact over 402 ticks |
| Machinegun sustained fire | `mcr13-t-mg-sustained-b` | ten rounds at 24-tick spacing; exact over 1302 rows |
| Swarmer spread | `mcr13-swarmer-m4-b`, `mcr13-swarmer-m4-c`, `mcr13-w42-swarmer` | volley timing 535/536 (D-29); max 3.4e-7 |
| Five rear items in action | `mcr13-mine-m4-rear-b`, `mcr13-oil-m4-rear-a`, `mcr13-glue-m4-rear-b`, `mcr13-emp-mine-m4-rear-a`, `mcr13-cluster-m6-rear-a` | max 1.2e-9 to 7.7e-9; cluster expiry with eight fragments |
| Ram-Booster collision | `mcr13-ram-buy-m4-a` against `mcr13-ram-control-m4-a` | P1 takes 31 against 7 in the control; health exact, max 3e-8 |
| Active armor absorbing a hit | `mcr13-p1-armor-m2-a`, `mcr13-t-armor-missile-a` | Missile absorbed at 530; exact (max 2e-16) |
| Nitro acceleration | `mcr12-nitro-prepared` (not in this checkout) | cited from notes; partial |
| Jumpjet launch and landing | purchased and prepared runs (not in this checkout) | cited from notes; partial |
| Motor, tire and armor upgrade effects | `mcr13-upgrade-*` (twelve runs) | top speed, acceleration, nominal speed and maximum health bit-identical at tick 504 |
| Ammo Up replenishment | `mcr12-natural-ammo-up` (not in this checkout) | cited from notes; partial |

Not in the gallery: any screenshot. No image is attached to this draft, so no `gh --attach`
upload is pending.

## Parity

Status per row and the evidence for each are in [MCR-13-PARITY-MATRIX.md](MCR-13-PARITY-MATRIX.md).

| Area | Verified (bounded) | Partial | Divergent | Missing |
| --- | ---: | ---: | ---: | ---: |
| Front weapons 0-8 and fragments (10 rows) | 9 | 1 (Plasma: no vehicle hit) | 0 | 0 |
| Rear items (5) | 5 | 0 | 0 | 0 |
| Specials (4) | 2 (Ram-Booster, Active armor) | 2 (Nitro, Jumpjets: raw absent) | 0 | 0 |
| Input (4) | 3 (left, right, throttle) | 1 (reverse and brake) | 0 | 0 |
| Upgrades (3) | 3 (parameter values at tick 504) | 0 | 0 | 0 |
| Pickups (2) | 0 | 2 | 0 | 0 |
| Damage paths (6) | 2 | 3 | 0 | 1 (hosted, native-only) |

Verified (bounded) means: a stored original comparison exists in this checkout, with a stated
tolerance, a pinned native test or replay, and a named scope. It is not a parity claim for the
whole row. The GOAL section 22 checklist (matrix section 12) keeps the acceptance bullets open
where the scope is partial.

## Validation (local, round 11)

Run locally on this machine. Remote CI is skipped for draft pull requests and is not relied on
(AGENTS.md). Display variables `DISPLAY` and `WAYLAND_DISPLAY` were unset for every ctest run.
No Wine, Xvfb, xvfb-run or GUI session was started.

| Check | Command | Result |
| --- | --- | --- |
| Dev build | `cmake --build --preset dev` | pass, 0 errors |
| Dev tests | `ctest --preset dev -E "renderer\|smoke\|ghosting\|mcr06-canonical\|headless-runner\|qa-harness-local\|viewer"` | 99 of 99 passed (the skipped asset-gated `native-race-projection-local-capture` is counted as passed by ctest). The first run had one failure, `docs-validation`, because this file did not yet exist; after adding it, `docs-validation` passes in both presets |
| Core build and tests | `cmake --preset core`, `cmake --build --preset core`, `ctest --preset core -E "..."` (same exclusions) | build pass; 96 of 96 passed (same counting); `msd-local-asset` disabled in this preset |
| New asset-free tests | `combat-cues` (routing with a recording consumer, playable keys, terrain reasons), `fun-participant-combat` (`test_scenario_terrain_cue_sink_is_read_only`) | pass in both presets |
| Docs | `python3 analysis/scripts/check_docs.py`; `ctest -R docs-validation` in both presets | pass ("documentation check passed") |
| Preservation audit | `python3 analysis/scripts/mcr_preservation_audit.py` then `--check` | regenerated; `--check` reports the artifacts current |

Not run: the 33-session frontend smoke matrix, any Wine or Xvfb session, any live race with the
Fun car-to-car pass or the terrain cue sink enabled. The SDL drive loop has no headless execution,
so the round-11 drive-loop change is covered by the build and by code review only.

## Storage

- No new raw captures were created in round 11. The stored comparisons used here already exist under
  `analysis/raw/qa-harness/` (ignored). The round-10 storage figures are in
  [MCR-13-PR-EVIDENCE.md](MCR-13-PR-EVIDENCE.md) section 5 (`analysis/raw` about 2.6 GB).
- Changed in this round (uncommitted): the evidence notes, the matrix and this draft, `docs/DEVIATIONS.md`
  (D-25, D-34), the source and test changes listed above. Generated audit artifacts are unchanged.

## Known gaps (not closed by this PR)

- **Plasma:** vehicle hit not captured; slope-wall collision not observed; lateral bank and bridges not run.
- **Moving targets:** rear items (glue, EMP-mine shield, fragment hit) against a moving car; Swarmer and EMP-Missile
  against a moving car; Disruptor penetration of a moving second vehicle; two or more moving opponents for Homing.
- **Rear expiry:** full-pool eviction integrated but not captured on the Original.
- **Nitro and Jumpjets:** comparison raw not in this checkout; other models, slopes and air time not verified.
- **Ram-Booster:** the car-to-car pass is not captured in a live race; the `c > 0` restitution branch and the
  spark (`FUN_00443fc0`) are not compared.
- **Active armor:** mine and collision sources against armor not observed; natural refill unobserved; the
  `+0xa14` presentation consumer is not modelled.
- **Upgrades:** driving consequences of motor, tire and armor beyond tick 504 are not measured.
- **Input:** reverse and brake carry a measured divergence on the solo course-24 reverse phase
  (`docs/DEVIATIONS.md`); reverse at speed and into barriers not captured; driver 2 has no right steer.
- **Audio:** no combat key has been heard in a run. Terrain keys (382, 397, 400, 409), fire keys (383, 379,
  395, 401, 405, 398) and impact keys are wired from the static tables and logs. The Standard MG vehicle and
  terrain variants are not played (cosmetic LCG).
- **Pickups:** Ammo Up natural run has no raw output in this checkout; Armor Up has no original pickup comparison.
- **Hosted fixtures** are native-only and are not Original evidence.

## Attribution

🤖 Generated with [Claude Code](https://claude.com/claude-code)
