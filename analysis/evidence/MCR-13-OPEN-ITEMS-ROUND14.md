---
title: "MCR-13 open items, round 14: wiring of the spark volume, key 362 and the hazard loop 417, pickup placers of kinds 20 and 23, the car-to-car pass default, course-24 drift re-derived"
summary: "Static x86 decode (pinned AsphaltDuell.exe) of the placers of pickup kinds 20 (key 418) and 23 (key 421), of the key-362 per-tick enqueue and the key-417 hazard-loop gate. Native: spark volume applied to the record, 362 and 417 wired (presenter), 100-record sound queue, car-to-car pass on by default in Fun sandboxes with a solo no-op, CombatScenario equivalence tests. Course-24 reverse drift re-derived: the two float fixes do not explain it."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - audio
  - pickups
  - collision
  - physics
---

# MCR-13 open items, round 14

## Scope and identity

- Pinned `AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (checked with `sha256sum` before the reads). Disassembly is the cached `objdump -d --no-show-raw-insn` of
  that file in the ignored `analysis/raw/mcr13-combat/text.dis`. Addresses are VAs (image base `0x400000`).
- No Wine, Xvfb, GUI or viewer run, and no ctest run matching the excluded patterns. The native checks are asset-free
  unit tests. The race viewer and the drive loop were built, not run.
- Labels: **static** = pinned x86 read here; **inferred** = reasoned from static facts; **unverified** = not
  established and not observed in any run.

## 1. Audio wiring (task 1)

### 1.1 Spark volume (`collision_barrier`, key 368)

- The pass emits one spark per pair with a positive impulse (`0x40e40f..0x40e46c`). The byte is
  `ftol((0.9 x + 0.1) * 255)` stored by `FUN_00443fc0` as its low byte (round 13, section 1.3).
- Native (`src/app/native_race_viewer.cpp`, `play_cues`): the event's `volume` now reaches `play_sound` as the level.
  The level is stored on the record (`SoundRecordQueue::set_volume`), and the gain and the positional fade use the
  record's byte. Before this round the byte was dropped at the route.
- Tests: `combat-cues` checks the byte through a recording sink (`test_spark_volume_reaches_recording_sink`).

### 1.2 Key 362 (tracked segment record, `FUN_0040c9f0`)

**Superseded trigger.** [MCR-14](MCR-14-RESULTS.md#hard-course-0-shadow-and-audio-regression)
traced the enclosing lap equality and the rank and participant-count writers.
The volume formula below still applies. The per-tick inference does not.

- **Static, re-read this round.** Gate: `[+0xac0] > 1` (`0x40cc54..0x40cc5d`). Index `movsbl [+0xb98]`; while
  `index < count - 1` (`0x40cc63..0x40cc73`) the routine enqueues key 362 (`push $0x16a`, `0x40cc9d`) at the car's
  position (`[+0x6f8]`, `[+0x700]`, `0x40cc85..0x40cca2`). The returned handle is kept only in `%edi` for the volume
  call; a handle below 0 skips the volume (`jl 0x40cd5d`). The volume is `trunc(255 / float(1 + 2 index / count))`
  (`0x40ccc2..0x40cce8`), set by `FUN_00443fc0` (`0x40ccf5`). `[+0xadc]` is cleared at `0x40cd5d`. So the routine
  enqueues a **new** record each tick it runs; there is no stored handle. This confirms round 13.
- Finish: at `index >= count - 1` the routine plays key 363 (`0x40ccfc..0x40cd1f`), not a 362 record.
- Native: `simulation::emit_segment_tracked_cue` emits one `segment_362` event per tick while `count > 1` and
  `index < count - 1`, with `segment_tracked_volume_byte`. The viewer calls it from `on_step` with the time-trial lap
  state (`on_session` stores `laps_started` and `config().laps`).
- **Inferred:** the native index is `max(0, laps_started)` and the count is `laps`. The writer of `[+0xb98]`
  (`0x420a99`, coordinator) is not traced, so the mapping from `b98` to a lap is an inference. Only time trials with
  more than one lap reach this path. Audibility is unverified.

### 1.3 Key 417 (type-2 hazard loop, `FUN_0040c280`)

- `FUN_0040c150` creates the persistent record (`push $0x1a1`, `0x40c25d`, volume `0xff`, flag 1). Its id is stored
  at `+0xa80`, and the playing flag at `+0xa9c`.
- **Gate (static, `0x40c396..0x40c41e`).** While `[+0x795]` (alive) is nonzero and the copied cooldown `[+0x7ac]` is
  nonzero, the routine sets the flag (`movb $1, 0xa9c`) and updates the record each tick (`0x444060` with the car
  position `[+0x6f8]`, `[+0x700]`, and `0x443f80`). Otherwise, if the flag is set, it stops the record
  (`0x443ef0`) and clears the flag (`0x40c405..0x40c419`).
- **Correction to round 13.** The record is **positional at the car**, updated every active step, not a sentinel-coordinate
  loop. The sentinel coordinates are the creation arguments only.
- `[+0x7ac]` is the cooldown copy taken before its decrement (`0x409568`, `0x409571`, round 13).
  `FUN_0040e550` arms `[+0x7a8] = 24` on a hit when it is zero.
- Native: `simulation::HazardLoopPresenter` keeps the copy as the cooldown left by the previous step and starts or
  stops on the gate. A hit that arms 24 gives 24 active steps (test `test_hazard_loop_presenter_window`). The viewer
  plays it on its own loop slot at the car (positional, gain 255, no attenuation for the local car) and stops it on
  reset.
- **Unverified:** the exact order of the gate relative to the decrement within one tick (the copy is read as the
  previous step's value). No runtime playback is observed.

### 1.4 Queue semantics (`FUN_00443e10`, 100 records)

- Round 13 decode: count at manager `+0x3c`, stride 40 from `+0x40`, a full queue returns -1 (the caller skips).
- Native: `include/mcr/audio/sound_record_queue.hpp`. Capacity 100. `enqueue` returns a handle or -1,
  `set_volume` stores the low byte (`FUN_00443fc0`), and `release_finished` drops records at their release tick.
  The viewer releases a one-shot at its clip end (120 Hz ticks, rounded up) and releases a record that the mixer
  refuses. Loops (365, 368, 380, 415, 417) are not counted.
- **Inferred:** the release point of an original record is not decoded. Clip-end release is the native policy.
- Test: `test_sound_record_queue_semantics` (100 live, the 101st refused, low-byte volume, release by tick, clear).

## 2. Pickup placers of kinds 20 (key 418) and 23 (key 421) (task 2)

### 2.1 Row layout and definitions (static)

`FUN_0040f060` writes 32-byte rows on the stack. Row `d` of the definition table is at stack base `0x84 + 0x20 d`:
the kind is its first dword and the contact key is at `+0x18`. Verified rows:

| Def | Row base | Kind (first dword) | Contact key (`+0x18`) | Note |
| --- | --- | --- | --- | --- |
| 5 | `0x124` | 20 | 418 (`movl $0x1a2`, `0x13c`) | attack-bonus statistic pickup |
| 6 | `0x144` | 10 | not used here | course record type 0 places def 6 |
| 7 | `0x164` | 11 | not used here | course record type 1 places def 7 |
| 8 | `0x184` | 12 | not used here | course record type 2 places def 8 |
| 9 | `0x1a4` | 21 | 420 (`0x1bc`) | Armor Up |
| 10 | `0x1c4` | 22 | 419 (`0x1dc`) | Ammo Up |
| 11 | `0x1e4` | 23 | 421 (`0x1fc`, `movl $0x1a5`) | CTF / Keep flag |
| 12 | `0x204` | 13 | not used here | course record type 5 places def 12 |

The row-to-definition reading is inferred from these stores and from the literal definitions pushed to the placers.

### 2.2 The placers

- **`FUN_00422e00(def)`** (`0x422e00`, `ret $4`): samples a face, retries against participants and objects, and calls
  `FUN_0040f630` (the rear-pool placer) with the definition (`0x422fcf`). The literal definitions it is called with are
  9 (`0x42077e`) and 10 (`0x42079e`) from the coordinator (`FUN_004201b0`), in loops over the armor and ammo counters
  `[+0x40fe4]` and `[+0x40fe8]`. Both counters are the respawn counts of round 13.
- **`FUN_00421920` / `FUN_00421926`** (the initial pool builder, called from the coordinator at `0x4200c4` when the
  state word `[+0x16d8]` is not 1). The entry table has two branches on `[+0x16d8] == 2`:
  - **state 2 (normal Fun setup, written at `0x422a12` by `FUN_004229f0`):** table A, entry `0x70 + 24 k` with
    `k = (mode == 2)`: definition 9 for Deathmatch and CTF (`k = 0`), definition 10 for Keep (`k = 1`). This is the
    path the native `initial_fun_pickups` already follows (9 then 10 for Deathmatch/CTF; 10 only for Keep).
  - **state other than 2 (`0x421b40`):** table B, a single entry `{5, 0.15}` at `0xa0(%esp)`, placing definition 5
    (kind 20). The count comes from the density `0.15` and a face-area sum (the sum is not decoded here).
- **`FUN_00423060`** (the flag placer, `0x42314e`): one call to `FUN_0040f630` with definition 11, so one flag object.
  Its callers are the Fun setup (`0x422d75`, guarded by `[+0x368] != 0`, the mode word: Capture and Keep) and the CTF
  capture (`0x42090c`, guarded by mode 1: the carrier at `[+0x41440]` is credited, the flag is placed again, and the
  carrier is cleared at `0x420911`).
- **Course records** (`0x4200d9..0x420196`): placed definitions 6, 7, 8 and 12 from the course's own records of
  types 0, 1, 2 and 5. Not part of kinds 20 or 23.

### 2.3 Conclusions

- **Kind 23 (key 421, CTF flag):** item identity is the capture flag. Placed once per placement, in Capture the Flag
  (mode 1) and in Keep the Flag (mode 2) at setup, and again after a CTF capture. Collection is the carrier
  assignment (`0x410083`, `[+0x58e0]`, read at `0x4207ae`). The native models the flag and the carrier in
  `FunFlagWorld`, which reports no pickup event. Key 421 stays **not wired**. Wiring needs a pickup event from
  `FunFlagWorld`, which is outside this round's files.
- **Kind 20 (key 418, attack-bonus statistic):** item identity is a statistic-only pickup (`FUN_0040eb50(0)`,
  no health, ammo, armor or protection change, no respawn, round 13). Its placer is table B of `FUN_00421926`, which
  the normal Fun setup does not reach (state 2). Amount, if placed: density 0.15 of the face-area sum. **Verdict: not
  used in Fun** (static). The native does not implement kind-20 collection. The open condition is the writers of
  state values other than 1 and 2 (`0x41c721`, `0x41d33d`, `0x421f29`, `0x422303`), which are not traced here.

## 3. Car-to-car pass in the live Fun race (task 3)

### 3.1 Audit of the loop (static and code)

- `native_original_drive_loop.cpp` runs the pass once per step, after the owner's physics and the hosted step. Its
  member list is the owner (`kLocalParticipant`), the QA stationary targets (only with `MCR_QA_FUN_CONTROLLED_PARTICIPANT`)
  and the hosted extra specs (`extra_front_participants`), each with a valid collision body. So the loop already runs
  the pass with **every local participant it hosts**.
- The live viewer hosts **no** second participant: it passes no extra spec and no `local_fire_participant` (D-33). The
  live Fun race therefore has one member, and the pass writes nothing. The viewer's Ram-Booster flag is applied to the
  owner before the loop (`fun_apply_ram_booster`), and the flag reaches the routine through the state.
- No second human is added by this round. A second drive and rear mapping is a caller choice (D-33) and needs input
  design that is out of scope here.

### 3.2 Default decision

- Enabled by default in Fun sandbox sessions with equipment. `MCR_FUN_VEHICLE_COLLISIONS=0` turns it off and `=1`
  forces it on. The default is off when `MCR_QA_FUN_CONTROLLED_PARTICIPANT` is set, because the QA target is not
  original and the existing QA baselines would change.
- Single-player is unaffected: one member gives no pair, so the routine is not called and no state is written (test
  `test_single_member_is_a_no_op`). `original_vehicle_collision_inputs` still gates the pass for a model without
  extents.

### 3.3 Equivalence with the CombatScenario pair path

- `test_two_participants_match_combat_scenario_pair` (fun-vehicle-collision-pass): two cars head-on. The pre-collision
  state is copied from a scenario step with collisions off. The pass runs on those copies. A second scenario with
  collisions on must agree exactly on the damage requests (victim, source, amount, blocked), the attribution, the
  positions and velocities of both cars, and the health. Run with and without the Ram-Booster flag on the source car,
  the flagged run gives the victim more damage in both paths.
- The drive loop itself needs an SDL window and is not run headless. The existing loop-order tests mirror its order;
  this round adds the pair equivalence. The loop wiring is verified by reading and by the viewer build only.

## 4. Course-24 reverse drift, re-derived (task 4)

Numbers checked in (no capture is present in this checkout):

- Tick 222 signed speed matches. A velocity drift of about 0.001 per tick starts at tick 223
  (`MCR-10-COURSE-CONTACT.md`, course-24 residual).
- The tick-283 wall graze: scaled distance 0.06366 against radius 0.06357, a margin of 9e-5. The earlier text said
  3e-5. The figures give 9e-5.
- The native sits 0.005 farther out at tick 283.

The two float fixes of 2026-12-08:

1. **`f_mag` float store** (`original_physics.cpp:1734..1736`, `0x408bbe..0x408bd0`): the product is rounded to float
   once. The relative change is at most 2^-24, so about 5e-8 for a slope force of about 0.87, and about 4e-10 per tick
   after the `/120` scale (round 12, section 1.2). Over the 60 ticks from 223 to 283 that is at most about 2.5e-8.
2. **Barrier float chain** (`original_barrier_impact`, `fun_damage.hpp`): changes the damage integer and the sound of a
   barrier contact. It has no physics effect (round 12, section 3), and no barrier contact occurs before tick 283.

**Conclusion.** Neither fix can produce a drift of about 1e-3 per tick or the 0.005 offset. The bound is about
2.5e6 times below the observed drift. The residual is not explained by float rounding. The drive term is not located,
and the capture (`analysis/raw/qa-harness/batch-c24-m7-left_turn`) is absent, so it cannot be re-measured. The
DEVIATIONS entry is updated to say so.

## 5. Native changes in this round

| File | Change | Test |
| --- | --- | --- |
| `include/mcr/audio/sound_record_queue.hpp` (new) | 100-record queue, handles, low-byte volume, release by tick | `combat-cues` (`test_sound_record_queue_semantics`) |
| `include/mcr/audio/combat_cues.hpp`, `src/audio/combat_cues.cpp` | status `static_tracked_volume` (362 wired through its volume); 417 wired as `static_loop_record` (presenter); evidence strings | `combat-cues` (wiring and playable keys) |
| `include/mcr/audio/sound_event.hpp` | `segment_tracked = 362`, `hazard_loop = 417` | `combat-cues` |
| `include/mcr/simulation/combat_cues.hpp`, `src/simulation/combat_cues.cpp` | `emit_segment_tracked_cue`, `route_cue_events_with_volume`, `HazardLoopPresenter` | `combat-cues` (`test_segment_tracked_emission_and_volume_routing`, `test_spark_volume_reaches_recording_sink`, `test_hazard_loop_presenter_window`) |
| `src/app/native_race_viewer.cpp` | spark and segment volumes to the record; queue gate in `play_sound`; hazard loop slot at the car; segment emission from the time-trial lap state; pass on by default (env rules) | build; the paths are not run (no window) |
| `tests/fun/fun_vehicle_collision_pass_test.cpp` | solo no-op; two-car equivalence with CombatScenario and Ram-Booster | `fun-vehicle-collision-pass` |
| `docs/DEVIATIONS.md` | D-25 and D-30 rows; course-24 drift entry | (documentation; `check_docs.py`) |

No inventory file, generated JSON or manual-review adjudication changed by hand.

## 6. Validation

- `cmake --build --preset dev`: built (154 steps).
- `mcr_combat_cues_tests`, `mcr_fun_vehicle_collision_pass_tests`: pass after the changes above.
- Local ctest (dev and core, with the excluded patterns) and `check_docs.py`, `mcr_preservation_audit.py` and its
  `--check`: see the report of this round.
- Not verified: audible playback of 362, 417, 368 (spark), or key 418 or 421; the mixer's use of the volume byte beyond
  the gain formula; the original's release point of a sound record; the viewer run (no window).

## 7. Open items after round 14

1. Key 362: the lap index mapping (`b98` to `laps_started`) and the writer `0x420a99` are not traced. Audible
   behaviour is unverified, and the 100-record cap is reached within one lap if the routine runs every tick.
2. Key 417: the exact order of the gate and the cooldown decrement within one tick, and the audio result, are not
   verified.
3. Key 418 (kind 20): table B of `FUN_00421926` is reached only outside state 2. The writers of the state word
   (`0x41c721`, `0x41d33d`, `0x421f29`, `0x422303`) are not traced.
4. Key 421 (CTF flag): needs a pickup event from `FunFlagWorld` (outside this round's files).
5. Live second participant: the viewer hosts none, so the live car-to-car pair is only tested by the equivalence test.
6. Course-24 reverse drift: the drive term is still unlocated; the capture is absent.
7. The original's sound-record release point and the mixer's use of the volume byte are not decoded.
