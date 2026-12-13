---
title: "MCR-13 round 16, native: P1-shooter EMP-latched special replay, flag pickup key 421 wired, parity-matrix upgrades"
summary: "Native-only round (no Wine). fun_pair_replay can now drive a P1 shooter, so the round-15 EMP-latched Nitro press (pilot mcr13-r15-emp-nitro-c2) is replayed end to end and matches the Original on the EMP window, the deferred boost at 888, the boost timer, health and positions (the charge is compared up to tick 850, the end of the Original's extra trace). An asset-free ctest covers the sequencing. Static decode of the pinned executable shows that the kind-23 contact (CTF and Keep flag) enqueues key 421 unpositioned; FunFlagWorld now reports the pickup and the live loop plays key 421. No runtime sample of key 421 exists in this checkout."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - special
  - emp
  - nitro
  - pickups
  - audio
  - qa-harness
---

# MCR-13 round 16, native

## Scope and labels

- Pinned `AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (checked with `sha256sum`). Disassembly: `objdump -d --no-show-raw-insn` of that file, read at the VAs below.
- No Wine, Xvfb or original launch was run in this round. The Original side of section 1 is the round-15 pilot
  `mcr13-r15-emp-nitro-c2` already in `analysis/raw/qa-harness/` (its `qa-io/` files were read, not rewritten).
- Labels: **observed** = a value in a captured run; **static** = pinned x86 read here; **native** = the production
  library or a native replay; **inferred** and **unverified** as in the other MCR-13 notes.

## 1. (a) P1 shooter in the native replay: EMP-latched Nitro press end to end

### 1.1 What changed (QA side)

- `analysis/qa_harness/fun_pair_replay.cpp`: new probe-only `FUN_PAIR_P1_WEAPON=ID:ROUNDS`. P1 gets one front weapon
  in slot 0 and fires with the `0x40` bit of `FUN_PAIR_P1_KEYS` (the existing grammar). Its muzzle half extent is
  `original_model_start_half_extent(P1 model)`, not the P0 argument. The `FUN_PAIR_PRINT_PARAMS` output also prints
  `muzzle1 bits`.
- `analysis/qa_harness/fun_pair_compare.py` (QA side, not in ctest):
  - `--p1-weapon ID:ROUNDS` (sets `FUN_PAIR_P1_WEAPON`) and `--extra ID:LEVEL` (sets `FUN_PAIR_EXTRA`).
  - The projectile trace follows the shooter: `fun_proj_state.bin` holds P1's pool when P1 shoots.
  - New `extra` block: charge (`fun_extra.bin` word 3, +0x978, covers ticks 498 to 850 only), boost timer
    (`telemetry.bin` P0 `booster_timer`, +0x874, every tick), and the EMP and boost windows of both sides.
  - Native columns 23 (`extra_remaining`) and 24 (`booster_timer`) are read.

### 1.2 Reproduction

```sh
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr13-r16/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp \
    build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
python3 -I analysis/qa_harness/fun_pair_compare.py analysis/raw/qa-harness/mcr13-r15-emp-nitro-c2 \
    --native-bin /tmp/mcr13-r16/fun_pair_replay --model0 7 --weapon -1 --rounds 0 --model1 4 \
    --levels 0,0,0 --fire-tick 504 --hold-until 509 --end-tick 1010 --world 41 \
    --p1-weapon 6:1 --extra 1:1 --collision --dat extracted/asphalt-duell/datfile.dat
```

The compare writes `native_pair_replay.csv` and `pair_compare.json` into the run directory (ignored raw path).
`--fire-tick` and `--hold-until` only drive P0, which has no weapon here; P1 fires from its manifest span `504:510:0x40`.

### 1.3 Result (`--collision`, 512 rows per car, ticks 498 to 1010)

| Field | Original (pilot files) | Native replay | Result |
| --- | --- | --- | --- |
| P0 and P1 health | `fun_duel_emp.bin`, telemetry | replay `health` | exact on every row (P0 80 to 70 at 527; P0 70 to 68 and P1 100 to 97 at 1000) |
| P0 EMP mask and counters | `fun_duel_emp.bin` | replay `emp_mask`, `emp0..5` | exact; EMP window 527 to 887 on both sides |
| P0 and P1 position and velocity | `fun_duel_emp.bin` | replay `x y vx vy` | max 4.4e-9 position (P1 y), 6e-8 velocity (P1 vy); tolerance 1e-6 for doubles |
| P0 extra charge | `fun_extra.bin` word 3 (498 to 850 only) | `extra_remaining` | exact over 352 rows, charge 1 on both sides. The spend at 888 is not compared: the Original's extra trace stops at 850 |
| P0 boost timer | `telemetry.bin` `booster_timer` | `booster_timer` | exact, 512 rows; first `168` at 888 on both sides, through 1010 |
| P1 projectile (P1 pool) | `fun_proj_state.bin` | native shot, shooter 1 | max 4.7e-9 (tolerance 2e-5) |

Timing: EMP first and last tick 527 and 887 on both sides; the press is held from 700, so the poll at 702 latches it
during the EMP. The boost starts at 888, the first tick after the clear (the deferral of `MCR-13-SPECIAL-ACTIVATION.md`
section 6.1). The compare reports these windows in `summary.extra.timing`.

**Car-to-car contact at tick 1000 (observed, same run).** `fun_collision_sign.py` reports one contact call, victim 1,
`c = -1.0` (approach); no `c > 0` call. The boosted P0 contact changes both health values. Without `--collision` the
native replay differs at 1000 (health by 2 for P0 and 3 for P1; y by 0.16), and with it the match is exact. This adds an
approach contact with a boosted car to the car-to-car evidence. It does not reach `c > 0`.

### 1.4 Controls and the test

- `tests/fun/combat_emp_latched_special_test.cpp` (ctest name `combat-emp-latched-special`, asset-free: synthetic cruiser
  model on flat ground, the same fixture pattern as `combat_scenario_test.cpp`). It runs `CombatScenario` with a P1
  EMP-Missile (weapon 6, one round) and a P0 Nitro charge:
  - `latched`: P1 fires 504 to 509, P0 holds the extra key 700 to 1010. Checks: the hit sets EMP after the fire and
    before the press, 10 damage, the press fires on the first tick after the clear, one charge spent.
  - `released`: as `latched`, but the key ends at 704. No activation, the charge stays 1.
  - `no_emp`: P1 does not fire. The press fires at its own poll (702).
- Fixture ticks (hit 581, clear 942 for the fixture) differ from the pilot's 527 and 888. The test asserts the order of
  events, not the pilot's numbers.
- Mutation check: the extra-sampler call in `src/simulation/combat_scenario.cpp` was changed to ignore the EMP state.
  The test then failed 2 checks (`boost starts on the first tick after EMP clears` and `one Nitro charge is spent, at the
  activation`); the released and no-EMP cases still passed. The file was restored byte for byte (`sha256sum -c`), and the
  test passed again.

### 1.5 Limits

- One pilot: model 7 (Nitro, levels 0/0/0) against model 4 (EMP-Missile, one round, levels 0/0/0), one EMP hit, one
  press. Other models, levels, moving EMP targets and protected EMP hits are not covered.
- The Original-side values are the pilot's observed rows. The pilot was not re-run.
- `fun_pair_replay` is a QA aid and is not in ctest, as before. The asset-free test covers the sequencing through
  `CombatScenario`; the replay path itself is shown by the compare above.

### 1.6 Muzzle extent check

The P1 `+0x80c` word in the pilot's `fun_collision_calls.bin` (tick 0, P1 block) is `0x3e0b8354`. The native
`original_model_start_half_extent(model 4)` gives the same bits (`muzzle1 bits=0x3e0b8354`). P0's argument value
`0x3e0a0f9e` (`fun_launch_car.bin`) matches its own trace word too.

## 2. (b) Pickup kind 23 (key 421, CTF and Keep flag)

### 2.1 Static decode (pinned binary)

Dispatch, verified in the disassembly:

- Definition 11 is written by `FUN_0040f060`: kind `movl $0x17` (23) at `0x40f3d9` (row base `0x1e4`), radius
  `movl $0x3d4ccccd` (0.05f) at `0x40f3f9`, contact key `movl $0x1a5` (421) at `0x40f404` (`+0x18`).
- Contact pass `FUN_0040f900`: for each car `i`, a collected object goes through the contact predicate `0x40cf60`
  (`call` at `0x40f9f4`). If the object's owner byte (`+0x14`) equals `i` and its latch `+0x16` is clear, no dispatch
  occurs. Otherwise `FUN_0040fcd0(object, i)` is called at `0x40fa12` with the car index as its second argument.
- `FUN_0040fcd0` reads the definition kind (`cmp $0x17` at `0x40fce7`), maps it through the byte table at `0x410134`
  (kind 23 gives index 10) and jumps through the table at `0x410104` to case `0x410083`.
- Case `0x410083..0x4100b8` (kind 23, the flag): sets the object's lifetime `+0x10` to -1 (the object is consumed), copies
  its position to coordinator `+0x58e4..+0x58ec`, stores the car index (`0x24(%esp)`) at `+0x58e0` (the carrier), and
  pushes the sentinel coordinates `0x501502f9` twice. It then joins the shared enqueue at `0x4100e3`, which reads the
  key from the definition row (`+0x18`, 421) and calls `0x443e10` at `0x4100f5`.
- The branch has no condition of its own: the only gate is the contact predicate of the pass.
- Flag placement: `FUN_00423060` calls `FUN_0040f630` with definition 11 and deployer `-1` (`0x42314e`, pushes at
  `0x423130..0x42313f`). Its callers, from the round-14 decode, are the Capture and Keep setup (`0x422d75`) and the CTF
  capture (`0x42090c`).
- Inferred: because the flag's deployer is -1, the owner test cannot suppress a flag contact. The store of the deployer
  into `+0x14` inside `FUN_0040f630` was not traced in this round.

Summary (static): contact with a flag object, with no flag being carried, consumes the object, sets the carrier and plays
key 421 with no position. The same branch serves Capture and Keep.

### 2.2 Native wiring

- `FunFlagWorld::update` records the collecting participant in `flag_collected_by()` on the tick the flag is acquired
  (the `pending_contact_` path that `stage_contact` sets from the car-object contact with radius 0.05, the def-11 radius).
  The record is cleared at the start of every update.
- `src/app/native_original_drive_loop.cpp` emits `CombatCue::flag_pickup` (unpositioned, tick `state.tick - 1`) through
  `on_fun_combat_cues` when the record is set. The viewer routes it through `play_cues`; `sound_for_cue_event` gives key 421,
  and the preload list includes 421 through `combat_playable_keys()`.
- Table: `CombatCue::flag_pickup` with key 421 and status `static_definition` (the same status as the Ammo Up 419 and
  Armor Up 420 rows, which are also definition keys).

### 2.3 Verdict

- Wired: the cue is emitted once per flag acquisition, for Capture and Keep, unpositioned, as the static branch requires.
- Not verified: audible playback; the tick of the original's enqueue relative to the native cue (the native uses the
  update's tick); the owner-latch path; a natural CTF or Keep run that logs key 421. The checkout has no `audio_events.txt`
  from a flag run (the two files present are round-13 hazard runs). The `call=0x004100f5` site is shared with other
  positional enqueues, so a log entry would have to show `id=421`.
- Round-13 and round-14 notes call key 421 "not wired" (the `FunFlagWorld` event was missing), and
  `MCR-13-COMBAT-PRESENTATION.md` lists its row's item as not established. This section supersedes both.

## 3. (c) Parity matrix

- Section 1, row 6 (EMP-Missile): the P1-shooter pilot is added as a direct observation (section 1.3), with the new
  `combat-emp-latched-special` test. Status stays verified (bounded).
- Section 3, Nitro row: the EMP-latched press is now observed in the Original and replayed natively (section 1.3), with the
  test. Status stays verified (bounded: model 7, levels 0, one press, one EMP case).
- Section 6, Vehicle collision (car to car): the tick-1000 approach contact of this run (boosted P0, `c = -1`) is added
  as an observation with the pass enabled. Status stays partial. `c > 0` is still not reached, and the live race is not compared.
- Section 5, pickups: a CTF and Keep flag row (key 421) is added as partial (static branch, native cue, no runtime sample).
  The pickups count goes from 2 to 3 rows.

## 4. Not done

- No Wine or Xvfb run. The Wine-owned files (`fun_purchase_contact_run.py`, the shim, `fun_drive_compare.py`,
  `docs/QA-HARNESS.md`) were not edited.
- No new original capture. The c2 files were read; the compare wrote only its own outputs into the run directory.
- `c > 0`, a live race with the car-to-car pass, the Plasma vehicle hit and the key-421 sample remain open.
