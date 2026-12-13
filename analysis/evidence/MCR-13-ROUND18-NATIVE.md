---
title: "MCR-13 round 18, native: follower pose probe, stored drive compares regenerated, and the round 15 to 17 partial-row re-audit"
summary: "Native-only round (no Wine, Xvfb, original launch or display). CombatScenario gains a probe-only pose setter, exposed to fun_pair_replay as FUN_PAIR_POSE_AT, so a follower can be placed behind an already-fast leader. The round 15 to 17 evidence is re-audited row by row. The car-to-car row moves to verified (bounded) on stored pair compares. The Jumpjets and Nitro drive compares had no stored output in this checkout, so they are regenerated from the existing run data and stored; both rows keep their status. No other partial row meets the upgrade rule."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - combat
  - car-to-car
  - parity
  - jumpjets
  - nitro
---

# MCR-13 round 18, native

Native-only round. No Wine, Xvfb, original launch or display-backed test was run. The canonical
`extracted/asphalt-duell/datfile.dat` was read only; its SHA-256 was not recomputed this round.
Files owned by the QA agent (`fun_purchase_contact_run.py`, the shim, `fun_drive_compare.py`,
`fun_pair_compare.py`, `docs/QA-HARNESS.md`) were not edited. The compare scripts were run
read-only: their outputs were written to copies or to new files in the run directory, never over
an existing file.

Status words follow `MCR-13-PARITY-MATRIX.md`. The upgrade rule is the matrix's: a stored original
comparison with a stated tolerance in this checkout, a pinned native replay of the same inputs, and
the scope named in the row.

## 1. Follower pose probe (task a)

### Code

- `include/mcr/simulation/combat_scenario.hpp`, `src/simulation/combat_scenario.cpp`:
  `CombatScenario::probe_set_car_pose(id, x, y, z, heading, vx, vy)`. It is applied before the
  update of the tick it is called for (the same place as `probe_set_front_remaining`). It sets the
  position, `ground_z`, `prev_ground_z`, `yaw`, `forward = (cos heading, sin heading)` (the original
  stores the yaw this way), the planar velocity, `speed = |v|`, and zeroes `vel_z`.
- It does not touch health, `car_active`, equipment, the smoothed controls (`ctrl_steer`,
  `ctrl_throttle`), the contact state or the EMP state. `face_id` and `current_layer` are not reset:
  the update re-derives the ground face from the position (`original_physics.cpp`, the face scan).
- `analysis/qa_harness/fun_pair_replay.cpp`: `FUN_PAIR_POSE_AT=TICK:CAR:X,Y,Z,HEADING,VX,VY`. The
  six values use the pose-word grammar (micro-units or 0x bit patterns, so exact doubles can be
  passed). HEADING is the yaw in radians. The car index is checked against the participant count.
  A warning is printed if the posed car is inactive at that tick, because the pose does not revive a
  destroyed or respawning car. The grammar is documented in the replay header. `docs/QA-HARNESS.md`
  is owned by the QA agent and was not changed.

### Test

`tests/fun/combat_scenario_test.cpp`, new block at the end of `main` (ctest `combat-scenario`, passes):

- The stored state right after the probe equals the set values exactly (position, z, yaw, forward,
  velocity, speed).
- The leader's trajectory is identical with and without the follower probe.
- An unposed follower stays parked at its start.
- The update of the posed tick moves the follower along its heading.
- The follower stays behind the leader for every tick of the 60 ticks after the pose.
- The posed follower keeps its velocity and takes no damage (no weapons).
- An unknown participant id throws `std::out_of_range`.

The test uses the flat synthetic ground of that file, so it checks the probe mechanics, not the
terrain.

### Native smoke (not an Original comparison)

Build: `c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr_fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp
build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a`. World 41, P0 model 7 from the
manifest's prepared pose, driven forward (`FUN_PAIR_P0_KEYS=0:260:1`), P1 model 4 starting at
(3.852646, -1.809) on the mesh. Baseline and posed run are both written to `/tmp`.

- At tick 200 P0 is at planar speed 3.48 heading -Y. P1 is posed 3 m behind it with the same velocity.
- P0 rows are identical to the baseline at ticks 199, 200 and 230.
- P1 is at speed 3.48 when posed and 3.40 after the update of tick 200, 3.33 at 201 and 2.23 at 230.
  The gap to P0 is about 3.1 m at tick 230.

Setup failures met on the way, recorded because they change how the probe is used: the P1 starts at
(20, -20) and (7.85, -1.81) were already destroyed (health -1) before the pose tick, and the pose does
not revive a destroyed car. The (7.85, -1.81) start also dropped below its start height. A scan of
candidate starts kept P1 alive at (3.85, -1.81), (4.85, 2.19), (4.85, -0.81), (5.85, -1.81) and
(4.85, -3.81); (3.85, -1.81) was used. A posed car needs a live state, on the course, with z at the
course height at that point.

## 2. Stored compares: regenerated and re-run

| Run | Native replay | Result | Stored output |
| --- | --- | --- | --- |
| `mcr13-r15-jump-space-a` | `fun_drive_compare.py --levels 0,0,0 --world 41 --extra-id 0 --end-tick 700` | 700 ticks; z 1.7e-9, vz 1.0e-8, x, y, vx, vy, health exact, charge exact | new `drive_compare.json` in the run directory |
| `mcr13-r15-nitro-space-b` | same, `--extra-id 1 --end-tick 760` | 760 ticks; x 1.7e-7, vx 2.3e-7, y 2.6e-8, vy 1.0e-7, health exact | new `drive_compare.json` |
| `mcr13-r16-jump-move-b` | same, `--extra-id 0 --end-tick 620` | 620 ticks; x exact, y 6e-12, vy 5.7e-11, z 1.3e-9, vz 1.0e-8, charge exact | new `drive_compare.json` |
| `mcr13-r17-jump-slope-a` | same, `--world 47 --extra-id 0` (default end tick 1000) | 502 ticks compared; z 8.9e-8, vz 2.9e-8, x 1.5e-8, vx 1.0e-7, launch term residual -1.1e-8 | new `drive_compare.json` |
| `mcr13-r16-sep-a` | `fun_pair_compare.py --collision` on a copy of the run | health exact; y 4.4e-9; vy 1.5e-8; identical to the stored `pair_compare.json` | not overwritten |
| `mcr13-r17-sep-m7-a` | same, on a copy | health exact; y 4.4e-9; vy 1.5e-8; identical to the stored `pair_compare.json` | not overwritten |

Points about these runs:

- Before this round, the Jumpjets and Nitro rows cited compares whose output was not in the checkout
  (`fun_drive_compare.py` prints JSON to stdout, and no output file was kept). The regenerated files
  close that gap for the stored-comparison requirement. The numbers are the ones the rows already
  cited, to the stated precision.
- The ramp run needs `--extra-id 0`. Without it the default does not install Jumpjets for this
  cell-3 purchase: the native side never launches, and the compare diverges at the press (tick 798,
  `vz` off by 0.888, x off by 0.39 at tick 1000). With the flag the run is exact. This is a tool
  default to report to the QA owner, not a fidelity finding. The round-17 slope claim reproduces.
- The output files are in `analysis/raw/qa-harness/<run>/`, which is gitignored; they are local
  evidence like the existing `pair_compare.json` files.

## 3. Re-audit of the partial rows (task b)

Every partial row of `MCR-13-PARITY-MATRIX.md` was checked against the evidence added in rounds 15
to 17 (the round notes, `docs/QA-HARNESS.md` rounds 15 to 17, and the run directories).

| Matrix row | Round 15 to 17 evidence that touches it | Decision |
| --- | --- | --- |
| Front weapon 2, Plasma | `mcr13-r15-plasma-fast-e` (vehicle hit at a fast target, exact, already listed) | Stays partial. Slope wall, bank, bridges and impact sound are still not observed. |
| Input, reverse and brake | None | Stays partial. |
| Pickup, Ammo Up | None | Stays partial (raw absent). |
| Pickup, Armor Up | None | Stays partial. |
| Pickup, CTF and Keep flag (421) | Offline chain (round 17); no Original log of key 421 | Stays partial. |
| Damage, self | None | Stays partial. |
| Damage, environmental | Hazard loop 417 window (round 17, already listed) | Stays partial: the countdown damage has no evidence, and the parked cadence has no exact compare. |
| Damage, vehicle collision | `mcr13-r16-sep-a`, `mcr13-r17-sep-m7-a` (exact on re-run); `mcr13-r15-emp-nitro-c2` (`c = -1`, exact) | **Upgraded to verified (bounded)**, scope named in the row (section 4). |
| Upgrade, geometry (walls, layered terrain) | Jumpjets ramp launch on world 47 (round 17); no wall or layer evidence | Stays partial. |
| Equipment lifecycle | Jumpjets charge 1 to 0 exact (regenerated compare); refill raw absent | Stays partial (refill). |
| Gameplay integration | None (no frontend or drive-loop run) | Stays partial. |
| Projectile outcomes | None new | Stays partial (penetration through a moving second vehicle). |

Two rows are already verified (bounded) and had stale scope text. Both are corrected, status unchanged:

- **Jumpjets:** the moving launch on flat ground (`mcr13-r16-jump-move-b`) and the ramp launch
  (`mcr13-r17-jump-slope-a`) are added to the bounded scope. Landing, descent and other models stay open.
- **Nitro:** the round-15 compare is stored (section 2). Scope unchanged.

The Ram-Booster special row is verified (bounded) and stays so. Its `c > 0` text is updated: the
separating branch is observed at about 0.8 planar speed without the booster; the booster source on a
separating contact and higher speeds stay open.

## 4. Matrix changes

`analysis/evidence/MCR-13-PARITY-MATRIX.md`:

- Summary, Damage paths: 3 verified, 2 partial, 0 divergent, 1 missing (was 2, 3, 0, 1).
- Section 3, Ram-Booster, Jumpjets and Nitro rows, section 6 vehicle-collision row, section 7 special
  and damage rows, section 10 items, and section 12 Ram-Booster and Jumpjets bullets: text updated
  as in sections 2 and 3 above.
- Section 6, vehicle collision: partial to verified (bounded). Scope: the listed two-car contacts with
  `--collision`, health exact and positions and velocities within 6e-8 (`mcr13-r13-unequal-b`,
  `mcr13-r15-emp-nitro-c2`, `mcr13-r16-sep-a`, `mcr13-r17-sep-m7-a`). Still open: the live race, a
  separating contact at higher speed, the booster source on a separating contact, three or more cars,
  the spark sound, and the `mcr13-moving-contact-b` compare that has no artifact with the step.
- Header refreshed to round 18, and a round 18 addendum added at the end.

## 5. Findings

- The round-17 note's "no row is upgraded" is superseded by one change: the vehicle-collision row.
- The higher-speed `c > 0` case is still open. The probe above is the tool for it: a follower placed
  behind a leader already at speed, then compared with an Original capture of the same pose. No such
  capture exists yet, and none was made in this round.
- The `fun_drive_compare.py` default for the extra slot did not select Jumpjets for the cell-3 slope
  run (section 2). It should be fixed by the QA owner.
- The first `cmake --build --preset dev` printed `ninja: warning: premature end of file; recovering`
  and then built normally. No cause was found.

## 6. Validation

- `cmake --preset dev` and `cmake --build --preset dev`: built. One warning, in
  `tests/fun/fun_damage_effects_test.cpp` (unused function), as in round 17.
- `cmake --preset core` and `cmake --build --preset core`: built.
- `ctest --preset dev` excluding `native-renderer-smoke`, `native-renderer-ghosting`,
  `native-track-renderer-texture-smoke`, `mcr06-canonical-appearance-validation`,
  `qa-harness-local-integration` and `headless-runner-safety`: 104 passed, 1 skipped
  (`native-race-projection-local-capture`, its capture fixture is absent). The first run failed only
  `docs-validation`, because this note did not yet exist; see the final run in the report.
- `ctest --preset core` with the same exclusions: 102 passed, 1 skipped (the same fixture) in the
  first run; the final run is in the report.
- `python3 analysis/scripts/check_docs.py` and `python3 analysis/scripts/mcr_preservation_audit.py`
  (regenerates `analysis/inventory/`) and `--check`: see the final run in the report.

## 7. Limits

- No Wine run, so no Original capture of the posed follower and no live race. The pose probe is a
  native tool, not parity evidence.
- The car-to-car upgrade is bounded to the listed pairs and their speeds. The separating case is
  observed at about 0.8 planar speed only; other speeds, masses and angles are open.
- The regenerated compares use the current replay binary. The slope run was also checked against the
  HEAD replay source; the output was identical.

## 8. Cached moving-contact replay

A subsequent native-only recheck copied the existing `mcr13-moving-contact-b` manifest and
`qa-io` into `analysis/raw/qa-harness/mcr13-moving-contact-r19/` and retained the new
`pair_compare.json` and `native_pair_replay.csv` there. The original capture and its earlier
comparison were not overwritten. The original manifest records the pinned executable hash
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT hash
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`; the local DAT
hash was checked again. No original execution was performed for this recheck.

```sh
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r19-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-moving-contact-r19 \
  --native-bin /tmp/mcr-r19-pair --model0 0 --model1 0 --weapon -1 --rounds 0 \
  --fire-tick 504 --hold-until 509 --end-tick 700 --world 41 --collision
```

**Observed:** the captured cars approach under scripted throttle and both lose seven health
at tick 569. **Differential:** health matches for both cars on all 202 compared rows; the
largest absolute position difference is 8.9e-9 and velocity difference 3.0e-8 (comparison
tolerance 2e-5). The pre-pose interval is outside this comparison. This head-on approach
does not establish higher-speed separating-contact behavior, other models, or live integration.
