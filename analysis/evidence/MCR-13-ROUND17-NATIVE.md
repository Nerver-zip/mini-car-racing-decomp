---
title: "MCR-13 round 17, native: offline playback of the combat cues, the live car-to-car default, and the partial-row audit"
summary: "Native-only round (no Wine, Xvfb or display). The race voice policy of the viewer moved into a portable helper, and asset-free and asset-gated tests now push the spark (368), tracked segment (362), hazard loop (417), terrain impact and flag (421) cues through the routing, the policy and the offline mixer. The Original audio logs in the checkout cover only the hazard loop 417 (two runs) and the type-2 hazard contact (no key); the other cues have no Original playback record here. The car-to-car pass now runs by default in the QA stationary multi-car fixture, which closes the default-off gap found in the live viewer; it is not captured live. Every partial row of the parity matrix is audited with its missing evidence, and the stale or inconsistent statements listed in its section 4 are corrected. No row is upgraded to verified."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - audio
  - combat
  - car-to-car
  - parity
---

# MCR-13 round 17, native

Native-only round. No Wine, Xvfb, original launch or display-backed test was run. The
asset-gated tests read the canonical `extracted/asphalt-duell/datfile.dat`, whose SHA-256
was checked (`0ee5d9ef...55ca4`). Files owned by the QA agent (`fun_purchase_contact_run.py`,
the shim, `fun_drive_compare.py`, `docs/QA-HARNESS.md`) were not read for edits and not changed.

Status words follow `MCR-13-PARITY-MATRIX.md`: **observed** (recorded from a running Original),
**static** (pinned executable), **native** (our implementation and tests), **inferred**, **unverified**.

## 1. Offline playback of the combat cues (task a)

### What changed in code

- `include/mcr/audio/race_voice.hpp`, `src/audio/race_voice.cpp` (new, in `mcr_core`): the
  positional list of one-shots, the mixer parameters of a one-shot (`race_one_shot_voice`) and
  of the hazard loop 417 (`race_hazard_loop`). They are the same expressions the viewer used
  inline, so behaviour is unchanged. `src/app/native_race_viewer.cpp` now calls them in
  `play_sound` and in the two hazard-loop branches of `on_step`.
- No change to the SDL backend (`src/platform/sdl_audio_backend.cpp`). The device callback is
  not exercised by any test; the dummy-driver test (`sdl-audio-dummy`) still only opens and plays
  a clip.

### What the Original records show (checked in this round)

Only two Original audio logs exist in the checkout, both from the type-2 hazard runs:
`analysis/raw/qa-harness/mcr13-r13-haz46-audio-a/qa-io/` and `mcr13-r13-haz46-parked-a/qa-io/`
(`audio_events.txt` and `audio_loops.txt`, written by the audio trace).

| Cue | Original record in the checkout | Native check | Verified | Not verified |
| --- | --- | --- | --- | --- |
| Hazard loop 417 (`FUN_0040c280`) | `audio_loops.txt`, slot 4, `id=417 gain=255 pan=0 hz=22050 loop=1` every tick. Flags `0x20` on ticks 540..563 of the pass-over run (the hit is at 539) and on 500..569 of the parked run (hits at 499, 523, 547); `0x1` otherwise. Reading `0x20` as the playing state is an inference, supported by the 24-tick span matching the cooldown. | `test_hazard_loop_matches_original_windows` runs `HazardLoopPresenter` with the cooldown model (arm 24 at a hit, count down one per step) and checks the start and stop ticks against the log: 540 and 564; 500 with no stop before 570. `test_hazard_loop_plays_and_wraps` and the asset test check the looping mixer voice at gain 1.0 (byte 255, master 100), priority 1, pitch 1. | Loop window and loop/gain/pitch parameters match the Original log, two runs. | Audible output; the clip content of the Original slot (only the resource key is logged); the release of a stopped loop. |
| Type-2 hazard contact | `audio_events.txt`: `tick=539 call=0x004100f5 id=-1` in the pass-over run; the parked run has the same `id=-1` contact entries. | Native contact (`mcr13-r13-haz46-a`, native exact over 202 rows). | The contact enqueues **no sound key**: the D3 "hazard sound has no key" statement is now observed, not only static. | None for the contact. |
| Spark, key 368 | No Original audio log for any car-to-car run (`mcr13-ram-*`, `mcr13-moving-contact-b`, `mcr13-r16-sep-a`, `mcr13-r15-*`). | `test_spark_reaches_mixer`: byte 113 from intensity 369; gain equals the table value and `collision_spark_gain`; one-shot output equals sample times gain; master 0 silences it. Asset test: the decoded 368 resource at byte 113. | Native chain and gain only. | Original enqueue, volume byte and sound: not observed. |
| Tracked segment, key 362 | No Original audio log for any Time Trial lap run. | `test_tracked_segment_362_reaches_mixer`: bytes 255 and 153 for index 0 and 1 of 3 laps; index 2 gives no 362 (finish key 363 instead). Asset test: 362 at byte 153. | Native chain, byte values and gain. | Original enqueue tick, lap mapping (`b98`) and volume. |
| Terrain impacts (382, 397) | No Original audio log carries any terrain key (382, 397, 400, 409 absent from every `audio_*.txt`). | `test_terrain_impacts_reach_mixer`: ground expiry of weapon 1 gives 382; weapon-0 expiry is silent (variant row); weapon-6 lifetime gives 397. Asset test: 382 and 397 decoded and mixed. | Native routing, key choice and gain. | Any Original terrain playback. |
| Flag pickup, key 421 | No Original audio log carries key 421. | `test_flag_pickup_421_reaches_mixer`: unpositioned, queued at master 50 (byte 127), gain = table(63). Asset test: 421 decoded and mixed at that gain. | Native routing and gain. | Original enqueue tick and sound. |

### Tests added (both pass locally)

- `combat-audio-playback` (asset-free, `tests/audio/combat_audio_playback_test.cpp`): synthetic clips
  with one distinct waveform per key, output rate 22050 Hz (one clip frame per output frame,
  so the expected samples are exact). Each chain runs emitter, routing, policy, `AudioMixer::play`
  and `AudioMixer::mix`. The gain is also checked against an independent evaluation of the
  FUN_004429e0 table.
- `combat-audio-local-asset` (asset-gated, `tests/audio/combat_audio_asset_test.cpp`, through
  `run_canonical_dat_asset_test.py`): the eight keys 362, 368, 382, 397, 400, 409, 417 and 421
  are read through the portable index parser. Each is pinned by length and FNV-1a 64 hash of its
  raw bytes (regression values for the canonical archive), decoded as 22050 Hz mono U8, and mixed
  through the policy. Pinned values: 362 = 41692 bytes; 368 = 8158; 382 = 16010; 397 = 6082;
  400 = 3567; 409 = 11775; 417 = 17245; 421 = 42452.

The viewer's own `play_sound` (SDL-bound) is not run by any test. The chain above is the same
code it calls, but the call site itself is checked by build and review only.

### Result for task (a)

The cue-to-mixer chain is verified natively for all five cue families (spark, 362, 417, terrain,
421) in the sense of route, key, gain and loop behaviour. Only the hazard loop 417 has an Original
record that the native timing is compared against. Audible playback of any of these cues is not
observed, and no Original record of keys 362, 368, 421 or the terrain keys exists in this checkout.

## 2. The car-to-car pass in the live viewer (task c)

### The gap

- The live viewer hosts no second car in normal play (D-33: the local second participant is
  opt-in and unbound). A solo Fun car has no pair, so the pass writes nothing.
- The only second car in a live race is the QA stationary fixture (`MCR_QA_FUN_CONTROLLED_PARTICIPANT`,
  IDs 1..7, copies of the owner's model placed ahead on its heading). Its cars are in the pass's
  member list (`FunQaStationaryParticipants::append_collision_members`), so the pass could act on
  them.
- The viewer disabled the pass whenever that fixture variable was set (`!qa_controlled`), "so the
  fixtures keep their baseline". A live owner that drove into a fixture therefore passed through it,
  with no car-to-car damage and no spark, unless the operator set `MCR_FUN_VEHICLE_COLLISIONS=1`.
  Nothing in the repository sets that variable together with the fixture.

### The change

- `simulation::fun_vehicle_collisions_requested(const char* env)` (in
  `include/mcr/simulation/fun_vehicle_collision_pass.hpp`): unset means on, `1` means on, `0` and
  any other value mean off. The viewer uses it for every Fun sandbox session with equipment, so
  the QA fixture now runs the pass by default.
- `test_viewer_default_policy` in `tests/fun/fun_vehicle_collision_pass_test.cpp` checks the five
  cases above.

### Behaviour change to be aware of

Any QA run that sets `MCR_QA_FUN_CONTROLLED_PARTICIPANT` without `MCR_FUN_VEHICLE_COLLISIONS` now
has the car-to-car step, and its baseline changes if the owner touches a fixture. To reproduce
the earlier fixture baseline, set `MCR_FUN_VEHICLE_COLLISIONS=0`. The QA owner should decide
which default the fixture runs keep.

### What is not verified

- No live run was made, so the new default has no live evidence. The pass is verified natively
  only by the existing `fun-vehicle-collision-pass` tests (routine equivalence, pair order,
  protection, spark gating, a single-member no-op). The loop order with the fixture members is
  covered by `test_loop_order_is_deterministic_with_collisions`.
- No Original capture of a live multi-car race with the pass exists.

## 3. Partial-row audit of `MCR-13-PARITY-MATRIX.md` (task b)

No status is upgraded this round, because no row gained an Original or native record that meets
the matrix's upgrade rule. The audit found the stale or inconsistent statements listed in section 4,
which are corrected in the matrix. The table lists every partial row with the evidence
it is missing.

| Matrix row | Status | Missing evidence (precise) | Change this round |
| --- | --- | --- | --- |
| Front weapon 2, Plasma | partial | Plasma against a wall of a slope: the shot is removed before the wall on worlds 42 and 43 (no capture of a wall hit). Lateral bank and bridge runs (world 40 is not on any menu route). D1 edge-height operand: static only. Plasma impact sound: not observed. | Vehicle hit text corrected: observed in `mcr13-plasma-veh-a` and `mcr13-r13-plasma-moving-d` (P1 60 to 30 at 517) and `mcr13-r15-plasma-fast-e` (60 to 30 at 635), native exact. Status stays partial. |
| Input, reverse and brake | partial | The solo course-24 reverse-phase drift (a measured divergence, `docs/DEVIATIONS.md`, decided at tick 283): its drive term is not located. Reverse at higher speed, into barriers and on slopes. Driver 2 right steer. | None. |
| Specials summary row (section 3 rows: Ram-Booster, Active armor, Nitro, Jumpjets) | verified (bounded) in all four rows | Summary said 2 verified and 2 partial, which contradicted the rows and section 7. | Summary corrected to 4 verified. Section 12 keeps its partial items (below). |
| Pickup, Ammo Up | partial | The raw output of the natural run `mcr12-natural-ammo-up` is not in `analysis/raw/`, so no tolerance comparison can be re-checked. The Original sound 419 and the banner are not in a stored file. Other worlds and placements. | None (no raw file). |
| Pickup, Armor Up | partial | No Original Armor Up run in the checkout. The test (`fun-low-health-latch`) is synthetic. The contact branch is static (`0x410034..0x410081`). Replacement RNG order and the skip for destroyed cars (`MCR-13-EQUIPMENT-CAPACITY.md` section 6). | None. |
| Pickup, CTF and Keep flag (kind 23, key 421) | partial | No Original log carries key 421. The enqueue tick relative to the Original is not observed, and neither is audible playback. The native chain is now tested offline (section 1). | Native audio chain test added; status stays partial. |
| Damage, self | partial | Own mine and own shot against self: no Original self-kill capture. The type-2 hazard self damage (source 0, 20 per hit, `mcr13-r13-haz46-a`, native exact) is the only observed self source. | Text states that the hazard self damage is observed. |
| Damage, environmental | partial | The countdown part has no damage evidence. Barrier: observed (course-edge contact, `mcr13-upgrade-drive-m0-m3b`, native exact). Type-2 hazard: observed on `mcr13-r13-haz46-a`. The parked cadence claim (`mcr13-r13-haz46-parked-a`) has no stored exact compare: `pair_compare.json` first differs at 499 with a P0 health difference of 40. No Original barrier sound record. | D3 "no key" now observed (Original contact enqueue id -1). The cadence claim is restated as unsupported by a stored compare. |
| Damage, vehicle collision (car to car) | partial | (1) A live race with the pass is not captured; the viewer now runs it by default in the QA fixture (section 2). (2) The spark (368) is not observed as sound. (3) Three or more cars, and a second moving car struck by a persistent projectile, are not observed. (4) `mcr13-moving-contact-b`: the stored `pair_compare.json` is the replay without the car-to-car step (native health shows no change at 569; the Original loses 7), so the round-12 "exact with the step" result has no stored artifact here. (5) Masses and speeds: the observed pairs are head-on at one speed, unequal models (`mcr13-r13-unequal-b`, exact), a separating contact (`mcr13-r16-sep-a`, `c > 0`, exact), a boosted approach (`mcr13-r15-emp-nitro-c2`, `c = -1`, exact) and a sideswipe with no contact (`mcr13-r13-sideswipe-b`). | `c > 0` text corrected (observed in round 16). The stored-compare caveat for `moving-contact-b` added. |
| Upgrade, the vehicle and geometry dimensions | partial (section 7 dimensions) | Geometry, walls: partial (world 43 ramp walls and the course edge only). Geometry, layered terrain: missing (world 40 bridges and overpasses, `MCR-13-TERRAIN-COVERAGE.md` round 11). | None. |
| Equipment lifecycle (section 7) | partial | Armor natural refill is unobserved. Consume and refill are observed for Jumpjets (`1 -> 0 -> 1`, raw not in this checkout) and Ammo Up (raw absent). | None. |
| Gameplay integration (section 7, section 8) | partial | The 33-session frontend smoke matrix has not been run in rounds 10 to 17. The drive loop has no headless execution. The live race with the car-to-car pass (section 2) is not captured. | None. |
| Projectile outcomes (section 7) | not labelled partial, but open items remain | A moving second vehicle struck by a persistent projectile (penetration) is not captured. The text "Plasma vehicle impact not captured" is stale: observed in three runs (table above). | Stale Plasma text corrected in the matrix. |
| Hosted-participant damage (section 6) | missing (native-only) | By design: hosted fixtures have no Original counterpart. The GOAL bullet "controlled targets" is met only as native evidence. | None. |

Section 12 partial bullets carry the same gaps; their missing evidence is the union of the rows
above, plus the following: the moving-target bullets for rear items (glue, EMP-mine shield and
fragment hit on a moving car), the "Ram-Booster collision behavior" bullet (live race), the
"Active armor" bullet (mine and collision sources), the "Motor, tire and armor effects on driving"
bullets (braking from a steady speed, steering, handling, grip; `MCR-13-UPGRADE-FORMULAS.md`), and
the "relevant original effects and feedback" bullet (no audible check for any key; the MG
variants and sprites are not played).

## 4. Corrections to the matrix and related text

- Summary table, Specials row: 2 verified and 2 partial became 4 verified, matching the rows
  and section 7.
- Section 1 row 2 (Plasma): "No vehicle-hit capture" was stale; the three observed hits are
  listed. The remaining open items are the wall and bank cases.
- Section 6 rows: the D3 "hazard sound has no key" statement now cites the Original contact
  enqueue (id -1) rather than static reading only; the parked cadence claim is restated as having
  no stored exact compare; the car-to-car row now cites `c > 0` as observed and the stored-compare
  caveat for `mcr13-moving-contact-b`.
- Section 12, "No combat fixture is accidentally enabled": the sentence "the viewer does not set
  the pass option" was stale since round 14 and is corrected. The row stays met: the hosted and
  live-fire options are unset in normal play; the pass is on by default in Fun sandbox sessions.
- `docs/HANDOFF.md`, `docs/DEVIATIONS.md` (D-30), `docs/FUNCTION_MAP.md` (`FUN_0040d9b0`) and
  `analysis/evidence/MCR-13-COMBAT-PRESENTATION.md` are updated for the new default and the
  Original audio records.

## 5. Remaining blockers

1. A live Fun race with the car-to-car pass against the Original (needs a Wine run; the QA owner
   decides the fixture baseline, see section 2).
2. Original playback records for the spark (368), tracked segment (362), flag (421) and terrain
   keys (382, 397, 400, 409). None is in the checkout; the hazard loop (417) is the only cue with a record.
3. Original raw output for the natural Ammo Up run (`mcr12-natural-ammo-up`) and for the Nitro
   prepared run (`mcr12-nitro-prepared`), both absent from `analysis/raw/`.
4. A stored native compare of `mcr13-moving-contact-b` with the car-to-car step, and a
   reproduction of the round-13 parked-hazard cadence (`pair_compare.json` shows a 40-point P0
   health difference from tick 499).
5. Plasma against a wall of a slope; lateral bank and bridge runs (world 40 reachability).
6. Reverse and brake: the course-24 drift term; reverse at speed, into barriers and on slopes.
7. Armor Up and Ammo Up on an Original course (natural pickup raw, Armor Up run).
8. The `c > 0` branch at other speeds and masses, and a three-car collision.
9. The frontend smoke matrix (33 sessions) and a headless run of the drive loop.

## 6. Validation (2026-12-08, this round)

- `cmake --preset dev` and `cmake --build --preset dev`: built, with no new warnings
  (one warning in `tests/fun/fun_damage_effects_test.cpp`, which predates this round).
- `cmake --preset core` and `cmake --build --preset core`: built.
- `ctest --preset dev` excluding the display-backed tests (`native-renderer-smoke`,
  `native-renderer-ghosting`, `native-track-renderer-texture-smoke`, `mcr06-canonical-appearance-validation`,
  `qa-harness-local-integration`, `headless-runner-safety`): 105 tests, 104 passed and 1 skipped
  (`native-race-projection-local-capture`, its capture fixture is absent in this checkout). The
  asset-gated tests ran on the canonical DAT.
- `ctest --preset core` with the same exclusions: 102 tests, 101 passed and 1 skipped (the same
  fixture); `msd-local-asset` is disabled in the core preset.
- New tests: `combat-audio-playback`, `combat-audio-local-asset`, and the policy case inside
  `fun-vehicle-collision-pass`.
- `python3 analysis/scripts/check_docs.py`: passes. `python3 analysis/scripts/mcr_preservation_audit.py`
  regenerated `analysis/inventory/` (coverage and reconciliation changed; the FUNCTION_MAP row edit
  carries through), and `--check` passes.
- `git diff --check`: clean.
