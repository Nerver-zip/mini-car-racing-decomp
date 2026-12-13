---
title: "MCR-13 projectile impact slots: accepted-hit visuals of FUN_00412650 and FUN_004128f0"
summary: "Static decode and captures of the impact effects of the vehicle-hit dispatch (FUN_00412650) and the terrain emitter (FUN_004128f0). Original records are captured for machine gun (ID 0), Homing (1), Plasma (2), Missile (3), Swarmer (5), Quantumtorpedo (7) and Disruptor (8) vehicle hits and for terrain expiries. The native list matches the captured slot, frame, countdown, victim and position fields. Pixels, mine/cluster visuals and RNG consumption remain open."
category: evidence
status: current
tags:
  - evidence
  - combat
  - visuals
  - missile
  - mcr-13
---

# MCR-13 projectile impact slots

Pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(`/mnt/asphalt`, verified by the runner). Labels: **observed** (capture or disassembly),
**inferred**, **unverified**. Closes the Missile explosion gap `D-41` for the vehicle-hit path.

## Status

| Item | Status |
| --- | --- |
| Missile (ID 3) accepted-hit explosion, slot 13 | Implemented and compared (see the Missile section). |
| Vehicle-hit IDs 0, 1, 2, 5, 7 and 8 | Implemented. Record-compared in six prepared standoff pair replays, with every snapshot and every position bit-exact ([Native comparison (2026-12-11)](#native-comparison-2026-12-11)). Pixels not compared. ID 9 has no Original capture. |
| ID 0 (machine gun) vehicle hit, slot 11 attached | Implemented. Gate decoded: arg4 is the victim's health not below zero after the hit (`FUN_0040c840` on `+0x908`). Captured in `mcr13-t3-mg-hit-b`. |
| Terrain expiries (`FUN_004128f0`): ground and edge for every ID; lifetime for ID 6 only | Implemented: slot table, expiry filter, shot layer, expiry position, world victim -1. Compared in three runs (see the native comparison). Lifetime expiry for ID 6 is not captured. |
| Mine, EMP mine and cluster visuals (contact, expiry, fragment hit) | Captured, implemented and matched: slot 13 (mine contact and fragment hit), slot 12 plus slot 18 attached (EMP contact), slot 12 (cluster expiry). Four native pair replays match every record; 16 to 20 blits per run match in RGB565 ([Mine, EMP-mine, cluster and kill records](#mine-emp-mine-cluster-and-kill-records-mcr-13-round-21-2026-12-11)). |
| Pool capacity | The native list caps at 140 entries. Original pool saturation is not compared. |
| Slot 24 (kill) and slot 14 (destroyed-driver explosion) | Observed and pixel-verified as Original blits (round 21). Round 22: produced natively by the destroyed-driver pass (`fun_destruction_effects.hpp`). Slot 14 at tick 499 and slot 24 at tick 584 match the Original's frame and countdown in every captured snapshot; slot 24 position matches exactly, slot 14 y differs by 0.0144 (open, see round 22). The trigger is tick parity, not a race start (D-43, partly closed). |
| Viewer draw | Slots 11, 12, 13, 14, 18, 20, 24 are drawn by `native_race_viewer.cpp` from their DAT 357 banks. Their RGB565 blits match the native compositor on the Original background (round 21, 0 mismatches in 86 blits). |
| RGB565 pixels and RNG consumption | Pixels: measured for the blits above. RNG: the mine, EMP and cluster contact and expiry spawns draw nothing on either side. Round 22: the destruction burst (`FUN_00410460`) and the vehicle-hit draw at `0x412691` are on the shared cosmetic LCG, with the same end state as the Original at ticks 499 and 584 and the MG hit at 528 (D-42 partly closed; the cluster fragment draw at 697 is not re-run). |

## Static decode (observed in `analysis/raw/mcr13-combat/text.dis`)

Reproduce the jump tables with `analysis/qa_harness/fun_impact_dispatch_static.py /mnt/asphalt/AsphaltDuell.exe`.

- **Vehicle-hit dispatch `FUN_00412650`** (RVA `0x12650`, `ecx` = front world, arg1 = slot, arg2 = victim
  index, arg3 = contact pointer, arg4 = flag). Jump table at `0x4128c4` over ID 0..8; IDs above 8 use the
  default case `0x412884`. Case targets: 0 `0x412738`, 1/3/5 `0x412884`, 2 `0x41276e`, 4 `0x412798`,
  6 `0x4127c2`, 7 `0x41283b`, 8 `0x41285d`.
- **Terrain dispatch `FUN_004128f0`** (RVA `0x128f0`; arg1 = slot). Jump table at `0x412aa4` over ID 0..9, the
  rest return. Every case spawns a world effect (victim `-1`). Callers: `0x412410` (ground contact in the projectile
  pass near `0x4123d8`), `0x4125f1` (lifetime expiry, only for ID 6), `0x412e35` (edge pass).
- **Spawner `FUN_00407850`** (RVA `0x7850`, `ret 0x18`). Arg3 must equal 1, otherwise it returns `-1`. It appends
  a 36-byte record to the pool (count `+0x13b0`, capacity `0x8c` = 140). Record fields: position (3 floats, copied
  from arg1), sprite slot `u16 +0x18` (arg2), countdown `i16 +0x1a` (the object's `+0x74`), frame `u8 +0x1c`, layer
  `u8 +0x1d` (arg4), `+0x1e` 0, victim `i8 +0x1f` (arg5; `-1` = world), flags `u8 +0x20` (arg6). A full pool drops
  the first record with flag bit 0 set.
- **Update `FUN_00407950`** (RVA `0x7950`). Per tick: `--countdown`; at `< 1`, frame `++` and countdown reloaded from the
  object's `+0x74`. When the frame reaches the object's `+0x6a` count, flag bit 0 ends the record (removed in the same
  update) and bit 1 resets the frame to 0 (a loop). The shared `FUN_00407850` pool is the one dumped as
  `scene_effects`.
- **Slot table.** The sprite-object table is at `pool+0x13cc` (scene pointer) plus `0x1aa6c`. The definition
  block is at the pointer `front+0x60d0`, which in the captured run is the same object (`0x1ff598`, equal to `pool+0x13cc`); its entries at `+0x1ada0..`
  hold slot numbers 11..25, and the gate bytes `+0x1af32..` are all 1 (observed, `fun_impact_ptr_000531.bin`).

### Per-field map (vehicle hit, FUN_00412650)

| ID | Branch | Slot field | Slot | Anchor | Gate | Native status |
| ---: | --- | --- | ---: | --- | --- | --- |
| 0 | `0x412738` | `+0x1ada0` | 11 | victim, only if arg4 != 0 | `+0x1af32` | not implemented |
| 1 | default | `+0x1ada4` | 13 | world (projectile) | `+0x1af34` | implemented (static) |
| 2 | `0x41276e` | `+0x1ada8` | 15 | victim, contact point | `+0x1af36` | implemented (static) |
| 3 | default | `+0x1ada4` | 13 | world (projectile) | `+0x1af34` | implemented, captured |
| 4 | `0x412798` | `+0x1adaa` | 16 | victim, contact point | `+0x1af37` | existing Laser list |
| 5 | default | `+0x1ada4` | 13 | world (projectile) | `+0x1af34` | implemented (static) |
| 6 | `0x4127c2` | `+0x1ada8` then `+0x1adae` | 15 then 18 | victim (+ EMP setter) | `+0x1af36`, `+0x1af39` | existing EMP list |
| 7 | `0x41283b` | `+0x1adb2` | 20 | world | `+0x1af3b` | implemented (static) |
| 8 | `0x41285d` | `+0x1adb0` | 19 | victim, contact point | `+0x1af3a` | implemented (static) |
| 9+ | default | `+0x1ada4` | 13 | world | `+0x1af34` | implemented for 9 (static) |

Terrain (`FUN_004128f0`) reads its own field set and is world-only: ID 0 and 9 use slot 11 (`+0x1ada0`), 1, 3 use
13, 2 and 6 use 15, 4 uses 16, 5 uses 11, 7 uses 20, 8 uses 19. Not implemented.

## Sprite objects (observed, `fun_sprite_objects_000531.bin`)

Each DAT 357 BM15 bank is one slot. Slot `k` is the `k`-th BM15 header in the resource (`analysis/evidence/MCR-13-LASER-PRESENTATION.md`,
"Bank order"). The captured object values for the slots used here:

| Slot | Bank offset | Frames (`+0x6a`) | Countdown (`+0x74`) | Flags (`+0x70`) | Note |
| ---: | ---: | ---: | ---: | --- | --- |
| 11 | 130138 | 10 | 6 | end | ID 0 (not implemented) |
| 13 | 178661 | 19 | 3 | end | Missile explosion (captured) |
| 15 | 459151 | 9 | 8 | end | EMP contact (existing) |
| 16 | 474534 | 9 | 6 | end | Laser (existing) |
| 18 | 501246 | 30 | 2 | loop | EMP active (existing) |
| 19 | 565031 | 9 | 7 | end | ID 8 |
| 20 | 575374 | 29 | 2 | end | ID 7 |

The 26 slot values are in `fun_sprite_objects_000531.bin` of run `mcr13-v-missile-dump-d`. Decode with
`analysis/qa_harness/fun_impact_records_parse.py <qa-io>`.

## Captured Missile records (observed)

Source: Original runs `mcr13-v-missile-dump-a`, `-b`, `-c` and `-d`. Their `config.txt` sets `MODE=batch`, `KEY=500:506:0x40`, `FUN_PREPARE_POSE_TICK=499`, `FUN_PREPARE_POSE=5482646,-2439214,0,3141593,-1000000,0`, `SCENE_DUMP=1`, `FUN_CAPTURE=531`, `FUN_CAPTURE=590` and `MAX_SIM_TICKS=610`. Each manifest reports `status captured`, `profile_restored True`, the pinned executable hash and P1 health 60 to 20. The purchase is not among these keys (`buy1` is null), so the loadout is not restated here.

Scene-effect snapshots (the slot-13 record in every snapshot listed; `count=1` unless noted; position identical in all, `4.878154754638672, -2.439213991165161, 0.029999999329447746`; layer 0, victim -1, flag 1):

| Original tick | Runs | Frame | Countdown |
| ---: | --- | ---: | ---: |
| 531 | a, b, c, d | 0 | 2 |
| 532 | a | 0 | 1 |
| 533 | a, b | 1 | 3 |
| 534 | a | 1 | 2 |
| 536 | a, b, c | 2 | 3 |
| 538 | a | 2 | 1 |
| 545 | a, b | 5 | 3 |
| 549 | c | 6 | 2 |
| 560 | a, b | 10 | 3 |
| 569 | a | 13 | 3 |
| 588 | b | none (count 0) | - |
| 590 | d | none (count 0) | - |
| 609 | b, d | none (count 0) | - |

The frame advances every three ticks, as the countdown reload (3, the object's `+0x74`) predicts. The effect is gone by 588; the `fun-projectile-impact` test pins removal at 587.

## Native comparison (prepared fixture)

Native capture `analysis/raw/qa-harness/mcr13-m-missile-impact-native`, made with the fixture environment `MCR_QA_FUN_MISSILE_MATCH=1 MCR_QA_FUN_EMP_IMPACT=1 MCR_QA_FUN_TARGET_PHYSICS=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_CAPTURE_PRE_HUD=1` and `analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --missile-fixture`. The invocation is not stored in the capture directory, so re-running it from this note is unverified. The native hit is at tick 427 (Original 531 minus 104).

- **Records (observed).** The native trace `emp_effect=13` appears at 427, 428, 429, 430, 431, 432, 434, 436, 441, 456 and 475, with frames 0, 0, 1, 1, 1, 2, 2, 3, 5, 10 and 16. Native 427, 428, 429, 430, 432, 434, 441 and 456 map to Original 531, 532, 533, 534, 536, 538, 545 and 560, and all eight frame indices agree. Native 431, 436 and 475 have no Original snapshot in the captured set. Position bits match the Original float32 value.
- **Explosion-only pixels (observed).** `analysis/qa_harness/fun_missile_explosion_diff_compare.py mcr13-v-armor-ctrl-a/qa-io/frames mcr13-v-armor-prot-a/qa-io/frames mcr13-m-missile-impact-native` (offset -144,77; Original 531 minus protected 531; native 427 minus 426) reports, in the explosion box: Original 656 changed pixels, native 661, 5 changed on one side only, 206 with different values on both sides, and 570 native-changed pixels outside the box. The 206 value mismatches all lie where the pre-hit backgrounds already differ (struck-car paint), so no explosion-attributable RGB565 mismatch remains in the box.
- **Raw registered RGB565 (not explosion-only).** `analysis/qa_harness/fun_missile_impact_frame_compare.py mcr13-v-armor-ctrl-a/qa-io/frames mcr13-m-missile-impact-native` finds 0 of 27,075 background pixels different at every pair, with the target excluded. Crop (8,925 px) and box (952 px) mismatches, Original/native: 530/426 (pre-hit baseline) crop 1,033, box 570; 531/427 crop 806, box 343; 532/428 crop 794, box 340; 536/432 crop 589, box 175; 545/441 crop 646, box 250. These include car paint, and the baseline pair already differs, so they are not used as parity evidence.
- **Not explained.** Native 426 to 427 changes 570 pixels outside the explosion box. Probably a native trail or smoke draw; unverified.

## Native comparison (2026-12-11)

Method (observed): `analysis/qa_harness/fun_pair_compare.py` runs `fun_pair_replay.cpp` with `FUN_PAIR_PRINT_IMPACTS=1` for each prepared standoff run (P0 pose at tick 499, weapon and fire script from the manifest, parked P1, world 41). Every captured Original `scene_effects` snapshot up to the replay end is compared on the impact slots (11, 13, 15, 16, 18, 19, 20): slot, frame, countdown, layer and victim exactly, and position as float32.

**Replay fire tick 504.** Each Original run's `fun_proj_state.bin` first holds a projectile at tick 504 (weapon 0, 1, 2, 5, 7 and 8 all), although the scripted fire is at 500. The pair replay therefore uses `--fire-tick 504 --hold-until 510`. Earlier runs at fire tick 500 matched only at a constant native offset of -4 ticks. The projectile travel time from spawn to first hit is 24 ticks in both versions (MG: Original spawn 504, hit 528; native spawn 500, hit 524), so the offset is the spawn latency, not an effect timing difference.

| Run | Weapon | Snapshots | Original records | Native records | Snapshots match | Positions bit-exact |
| --- | --- | --- | --- | --- | --- | --- |
| `mcr13-t3-mg-hit-b` | 0 (MG) | 39 | 13 | 13 | 39 of 39 | 13 of 13 |
| `mcr13-t6-homing-hit-d` | 1 (Homing) | 23 | 19 | 19 | 23 of 23 | 19 of 19 |
| `mcr13-t7-plasma-hit-a` | 2 (Plasma) | 59 | 9 | 9 | 59 of 59 | 9 of 9 |
| `mcr13-t8-swarmer-hit-a` | 5 (Swarmer) | 99 | 30 | 30 | 99 of 99 | 30 of 30 |
| `mcr13-t9-quantum-hit-a` | 7 (Quantumtorpedo) | 119 | 37 impact (37 slot-24 excluded) | 37 | 119 of 119 | 37 of 37 |
| `mcr13-t10-disruptor-hit-a` | 8 (Disruptor) | 119 | 125 | 125 | 119 of 119 | 125 of 125 |

Terrain expiries (`analysis/qa_harness/fun_proj_compare.py`, native replay `fun_proj_native_replay.cpp`, which takes the expiries of the world projectile list):

- `mcr13-t1-mg-wall-a`: 29 snapshots, 24 records, all matched, all positions bit-exact.
- `mcr13-t11-missile-wall-a` (Missile edge and wall): 59 snapshots, 15 records, all matched. Maximum position difference 7.45e-9 (one float32 ULP, in z); no record is bit-exact in all three coordinates.
- `mcr13-r202-w43-plasma-original` (Plasma ground): 7 snapshots, 2 records, all matched, bit-exact.

Limits (observed and inferred): the replay fire tick is calibrated to the Original's observed spawn tick, so these matches do not measure the native game's own fire-to-spawn latency (unverified). The earlier fire-tick-500 result is preserved in this note only; the stored `pair_compare.json` files now hold the 504 results. The victim field of world effects was corrected to -1 during this session (the native list had stored the struck car index), which is why the terrain and vehicle comparisons above were rerun after the fix.

## Native implementation

- `include/mcr/simulation/fun_projectile_impact_effects.hpp`: slot definitions (countdown, frames, loop flag); the vehicle-hit ID table (`add`, including the ID 0 gate `hit.weapon_id == 0 && hit.destroyed_after_hit`); `add_terrain` for expiries (`fun_terrain_impact_slot`: 0, 5, 9 to slot 11; 1, 3 to 13; 2, 6 to 15; 4 to 16; 7 to 20; 8 to 19; lifetime only for ID 6); the 140-entry list; `step`, the update of `FUN_00407950`. Attached entries keep the victim and the contact-local point; world entries store `kWorldVictim` (-1).
- `include/mcr/simulation/fun_front_projectile_world.hpp`: `Hit::destroyed_after_hit`, and `FunProjectileExpiryEvent::layer`.
- `include/mcr/simulation/combat_scenario.hpp`, `src/simulation/combat_scenario.cpp`, `include/mcr/simulation/fun_participant_combat.hpp`, `src/simulation/fun_participant_combat.cpp`: the list is fed per participant by `add(hits)` and `add_terrain(expired)` and advanced once per tick.
- `src/app/native_original_drive_loop.cpp`: `projectile_impacts` beside the Laser and EMP lists. Fed by `add(hits)` and `add_terrain(world().expired())`; hosted front worlds feed `add_terrain(expired(i))`.
- `src/app/native_race_viewer.cpp`: loads DAT 357 banks 130138 (slot 11, 10 frames), 178661 (slot 13, 19 frames), 565031 (slot 19, 9 frames) and 575374 (slot 20, 29 frames), selected by slot in the draw switch. The draw path is the existing EMP compositor path.
- `tests/fun/fun_projectile_impact_test.cpp` (`fun-projectile-impact`): captured timelines for Missile, MG, Homing, Plasma, Quantumtorpedo and Disruptor; the ID 0 gate; the terrain slot table; the terrain expiry filter; MG and Plasma ground terrain timelines.
- `analysis/qa_harness/fun_proj_compare.py`: `compare_impact_effects` (slot-filtered, with the best constant tick offset reported); `fun_pair_compare.py` runs the same comparison for pair replays.
- `analysis/scripts/mcr-fun-frontend-smoke.py`: the EMP impact hit check accepts weapon 3 when the Missile match flag is set.

## Shim research dumps

`analysis/qa_harness/shim/dinput_qa_shim.c` writes four read-only files with `SCENE_DUMP=1`, next to the existing
`scene_effects_*.bin`: `fun_impact_table_<tick>.bin` (a hypothesised block at the coordinate pointer plus `0x44c0 + 0x1ada0`; it was **not** the definition block and read all zeros); `fun_front_ptrs_<tick>.bin` (front-world pointer fields); `fun_impact_ptr_<tick>.bin`
(the 0x1a0-byte block at the pointer `front+0x60d0` and that pointer); `fun_sprite_objects_<tick>.bin` (26 slots). The rebuilt shim DLL SHA-256 is `568c1fb887d5b1431520c271c6a2ba89c73e54ae48c2476abed00a7799f64741` (`shim_dll_sha256` in `mcr13-v-missile-dump-d/manifest.json`).

## Mine, EMP-mine, cluster and kill records (MCR-13 round 21, 2026-12-11)

Pinned build: Asphalt Duell, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Run directories are local and ignored under `analysis/raw/qa-harness/`. Labels: **observed** (Original capture or native replay), **inferred** (static decode or pattern), **unverified**.

### Original records (observed)

| Event | Run (pixel run; native pair run) | Slots and ticks |
| --- | --- | --- |
| Standard mine contact (`defense:1`, model 4) | `mcr13-x2-mine-contact-pix-a`; `mcr13-x1-mine-contact-a` | Slot 13, two pool objects at 600, to 649 |
| EMP mine contact (`defense:4`, model 4) | `mcr13-x2-emp-mine-pix-a`; `mcr13-x1-emp-mine-contact-a` | Slot 12 (flag 0) and slot 18 (attached, loop, countdown 2) at 600 |
| Cluster mine expiry (`defense:5`, model 6) | `mcr13-x2-cluster-frag-pix-a`; `mcr13-x1-cluster-contact-a` | Slot 12 (flag 1) at 613 (frame 0) and 650 (frame 9) |
| Cluster fragment hit, parked car | `mcr13-x2-cluster-frag-pix-a`; `mcr13-x1-cluster-frag-a` | Slot 13 at 698, 705 and 729 (hit at 697) |
| MG hit, pose y -4439213 | `mcr13-x2-mg-hit-pix-a` | Slot 11 at 528 to 535 |
| Quantumtorpedo kill, pose y -4439213 | `mcr13-x2-quantum-kill-pix-a` | Slot 24 (frames 0 to 21) and slot 20, from 584 to 669 |
| Pose ambient, start pose y -8439213, fire 500 to 506 | `mcr13-x2-slot14-pix-a` (also `mcr13-t2-mg-hit-a`) | Slot 14 from 502 to at least 549 (frames 1 to 12) |

Slots 22 and 23 also appear as persistent 28x15 single-frame objects in several runs. Bank 704428 is the refill bank of FUN-MODE-RULE-STATIC (effect 122), so slot 23 is a pickup, not an impact effect. Slot 22 (bank 703254) is not identified.

### Native comparison (observed)

- `x1-mine-pair`, `x1-emp-pair`, `x1-cluster-contact-pair` and `x1-cluster-frag-pair`: every IMPACT record matches in slot, frame, countdown, layer, victim and float32 position (`all_match`).
- MG control `x2-mg-pair` (fire 504, hold 510, end 600): four slot-11 records match at offset 0.
- Quantumtorpedo kill `x2-quantum-pair` (fire 504, hold 510, end 620): four slot-20 records match; slot 24 is excluded from the comparison and not produced natively (D-43).
- Start-pose `x2-slot14-pair` (end 549): no slot-14 record is produced natively (five Original records excluded, D-43).

### Native implementation (inferred from the static decode, now implemented)

- Standard mine contact (`FunRearMineWorld::contact_pass`, default case): slot 13 at the mine position, with the deployer's layer (`Mine::layer`, set at deploy). Only layer 0 is captured.
- EMP mine: slot 12 when the damage applies; slot 18 attached to the victim when `car.emp.activate` returns true (the `FUN_0040e5a0` mask-clear result).
- Cluster expiry: slot 12 at the mine position, before the eight fragments. Fragment hits use the default slot-13 case.
- `CombatScenario` and the drive loop (`native_original_drive_loop.cpp`) both feed the lists. The drive loop keeps slot 18 in the EMP list, so it is drawn once.
- `native_race_viewer.cpp` loads the slot-12 bank (142829, 23 frames).
- The native pool still caps at 140 entries without Original eviction.

### Static decode (observed in `text.dis`; roles inferred)

- `FUN_00407850` call at `0x40ffbf`: EMP slot-18 attach (cited in `fun_emp_impact_effects.hpp`).
- `FUN_004101c0`: slot-12 spawn at `0x410219` (flag 1, countdown 4, victim -1), then eight `FUN_00411390` fragments.
- `FUN_004201b0` loop `0x420501..0x420548`: per driver, a test through `FUN_0040c840`, then `FUN_0040d380` (destroyed-driver handler, FUNCTION_MAP), then `FUN_00410460` at `0x420548` (destruction burst, FUNCTION_MAP).
- Slot 14 and slot 24 producers are not identified. Spawn sites `0x420372`, `0x42059d` and `0x420865` are in `FUN_004201b0`, and `0x423017` and `0x423198` are in `FUN_00422e00` and `FUN_00423060`. None of them was proven to be the producer.

### Cosmetic stream (observed; `FUN_COSMETIC_RNG_FULL`, 20-byte rows)

Every run starts with three draws at `FUN_0040f630` (`0x40f839`, rear frame) at tick -1, with states 0, 2531011, 505908858 and 3539360597.

| Event (tick) | Original draws | Native replay |
| --- | --- | --- |
| Standard mine contact (600) | None | None (`x1-mine-pair`) |
| EMP mine contact (600) | None | None (`x1-emp-pair`) |
| Cluster expiry (612 to 613) | None | None (`x1-cluster-contact-pair`) |
| Cluster fragment hit (697) | One draw at `FUN_00412650` (`0x412691`): 3539360597 to 159719620 (value 2437) | None over 760 ticks (`x1-cluster-frag-pair`) |
| MG hit, ID 0 (528) | One draw at `FUN_00412650`: 3539360597 to 159719620 | Same state transition and value, at tick 532 (seeded with 3539360597) |
| Pose ambient (499) | 62 draws at `FUN_00410460` (seven sites `0x41048e`, `0x4104c5`, `0x4104dc`, `0x4104f9`, `0x410583`, `0x4105a5`, `0x4105c7`) | One draw at 532 (state 0 to 2531011, seed 0) on a non-burst path, with no Original counterpart in the window (`x2-slot14-pair`; unexplained) |
| Quantumtorpedo kill (584) | One `FUN_00412650` draw, then 68 `FUN_00410460` draws | None over 620 ticks (`x2-quantum-pair`) |

Observed conclusions: the mine, EMP and cluster spawn paths draw nothing on either side. The vehicle hit draws once on the shared stream. The native MG replay consumes the same state transition but four ticks later (532 against 528, unverified cause). The native fragment hit and the native kill consume nothing, so the 62 and 68 burst draws and the fragment draw are not reproduced (D-42).

### RGB565 blits (observed)

`analysis/qa_harness/fun_rear_sprite_verify.cpp` now takes an impact bank table (slots 11 to 24) in addition to the rear table, which is unchanged. It composites each captured object with the native compositor over the captured Original background and compares the result with the Original's post-blit raster.

| Slot | Blits | Changed pixels per blit | Masked and unmasked mismatches |
| ---: | ---: | --- | --- |
| 11 (MG hit) | 4 | 33 to 68 | 0 |
| 12 (cluster expiry, EMP contact) | 15 | 12 to 879 | 0 |
| 13 (mine contact, fragment hit) | 16 | 263 to 1559 | 0 |
| 14 (pose ambient) | 5 | 4010 to 4907 | 0 |
| 18 (EMP attached) | 10 | 179 to 591 | 0 |
| 20 (Quantumtorpedo kill) | 4 | 804 to 1589 | 0 |
| 24 (Quantumtorpedo kill) | 5 | 2944 to 7374 | 0 |
| 22, 23 (persistent, not impact) | 27 | 39 to 275 | 0 |

Total: 86 blits, 0 mismatches. Sheets are in `analysis/raw/pr-evidence/mcr13-visual/*-sheet.png` (local, ignored). Scope: this checks the compositor on the Original background using the Original's captured object fields. It does not test native placement or frame timing; the IMPACT record comparisons do that.

### Not modelled and open (round 21)

- Slot 24 (kill) and slot 14 (pose ambient) have no native producer. The native kill shows no 136x144 explosion (D-43).
- The vehicle-hit draw on fragment hits and kills, and the `FUN_00410460` bursts, are not modelled natively (D-42).
- Slot 14 trigger: the 62 `FUN_00410460` draws at tick 499 suggest a destruction-related effect caused by the start pose, not a race start (the earlier "race start" label is withdrawn). Unverified: no health trace for that run.
- The start-pose replay (`x2-slot14-pair`) shows one native draw at tick 532 with no Original counterpart in the window (the Original has no MG or terrain draw there). The pose-run replay is therefore not a control for the slot-14 path; the cause is unverified.
- Slots 15, 16 and 19 were not captured in this round.

## Destroyed-driver burst and explosion slots 14 and 24 (MCR-13 round 22, 2026-12-11)

Pinned build SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Labels as above.

### Static decode (observed in `analysis/raw/mcr13-combat/text.dis`)

- Destroyed-driver loop of `FUN_004201b0`, `0x420501..0x4205f2`: per driver, `FUN_0040c840` (health below zero), then `FUN_0040d380` (`0x420537`), then `FUN_00410460` with `ecx = esi+0x2c2b0` and args (driver, car) at `0x420548`, then the explosion spawn at `0x42054d..0x42059d`.
- Explosion spawn: `test $1, [esi+0x16d4]` (`0x42054d`). `[esi+0x16d4]` is the coordinator tick (`FUN-MODE` clock, see `MCR-10-VEHICLE-PHYSICS.md`). Odd ticks take the branch that passes slot `movswl 0x231e2(%esi)` with gate byte `0x23371`; even ticks take slot `0x231f6` with gate `0x2337b`. Both pass victim -1, flag 1, layer `[car+0x7b8]`, and countdown/frame from the slot definition. The gate byte must be 1 for `FUN_00407850` to add the record.
- Position argument: `lea 0xa4(%ebx)` with `ebx = car+0xac4`, that is car `+0xb68`. This is the render anchor that `FUN_0040b9c0` writes at `0x40bada..0x40bb17` (see `MCR-13-LASER-PRESENTATION.md` and `MCR-10-ORIGINAL-CAMERA.md`): `anchor = pos - forward * field_7dc`. The sprite reads the last rendered position. In [V14](MCR-14-CPU.md#v14-cosmetic-state-and-debris-on-a-crowded-grid)
  the separate debris burst uses the current simulation position at
  `0x410558..576`.
- Burst `FUN_00410460` (`0x410460..0x410616`): constants read from the pinned file (`.rdata` VAs `0x45c5e0`, `0x45c5dc`, `0x45c5d8`, `0x45c5d4`, `0x45c5d0`, `0x45c3cc`, `0x45c5cc`, `0x45c580`, `0x45c5c8`, `0x45c3a8`, `0x45c5c4`). `0x45c5d8` is 1.570796251296997 (one binary32 ULP below the pi/2 constant at `0x45c5e8`, which `FUN_004106e0` uses). The native burst now uses the `0x45c5d8` value in the burst. The seed-zero A1 test still passes.

### Original RNG (observed; `fun_cosmetic_full_calls.bin`)

| Run | Tick | Draws | Start to end state | Spawned slots |
| --- | ---: | ---: | --- | ---: |
| `mcr13-x2-slot14-pix-a` | 499 | 62 at `0x41048e..0x410583`, `0x4105c7` (14 gates + 8 x 6) | 3539360597 to 3566475267 | 8 |
| `mcr13-x2-quantum-kill-pix-a` | 584 | 1 hit draw at `0x412691` (3539360597 to 159719620, value 2437), then 68 (14 + 9 x 6) | 3539360597 to 3013470472 | 9 |
| `mcr13-x2-mg-hit-pix-a` | 528 | 1 hit draw at `0x412691` | 3539360597 to 159719620 | n/a |

The three pre-race draws at tick -1 (`0x40f839`) take the stream from 0 to 3539360597 in every run.

### Native comparison (observed in round 22 replays)

Replays use `analysis/qa_harness/fun_pair_replay.cpp` compiled against `build/dev`, with the `native_command` saved in each run's `pair_compare.json`, `FUN_PAIR_LEVELS=0,0,0`, the prepared pose applied at tick 499 by `FUN_PAIR_POSE_AT=499:0:<manifest p0_pose_um>,0,0` (the compare script's `--pose-at` behaviour), `FUN_PAIR_PROJECTILE_RNG=3539360597` (the pre-race state) and `FUN_PAIR_PRINT_COSMETIC=1` / `FUN_PAIR_PRINT_IMPACTS=1`.

- Start-pose kill (499): `COSMETIC,499,3539360597,3566475267`, equal to the Original's end state. Slot 14 records at 499 (countdown 3 after the spawn tick), 502 (frame 1, countdown 4), 505 (f1 c1), 510 (f3 c4) and 520/549 match the five `scene_effects` snapshots (frame and countdown, 5 of 5).
- Quantumtorpedo kill (584): `COSMETIC,584,3539360597,3013470472`, equal to the Original's end state (hit draw and burst together). Slot 24 at 584, 585, 600 and 616 (frame and countdown) match the four snapshots inside the replay (end tick 620). The Original's snapshot at 669 is outside this replay. Slot 20 (the vehicle-hit record at 584) is unchanged.
- Slot 24 position: native `(4.85264635, -2.48565197, 0)`, Original `(4.852646350860596, -2.485651969909668, 0)`. Exact to binary32.
- Slot 14 position: native `(5.48264647, -2.50006795, 0)`, Original `(5.482646465301514, -2.485651969909668, 0)`. x matches; y differs by -0.01442 (open). The destroyed car in this replay is P0 with model 4 (the replay's `--model0 4`). The Original's anchor offset is 0.046438, the same as the model-0 car in the quantum run (P1). The native model-4 centre gives 0.060854. Either the Original's P0 uses a different model or the native centre for model 4 is wrong. Not resolved.
- MG vehicle hit (528): with the same teleport the native hit and draw are at 528 with the Original's state transition (3539360597 to 159719620) and the slot 11 records start at 528. The earlier 4-tick offset (532) came from replaying without the prepared-pose teleport: the native car missed the MG hit and drew a ground record at 532 instead. The offset is a replay-setup artifact, not a cue delay.

### Implementation (round 22)

- `include/mcr/render/destruction_effect.hpp`: `spawn_fun_destruction_burst` (all spawned slots written, object index unassigned). `spawn_canonical_destruction_burst` keeps the A1 nine-object mapping as a wrapper with the same draws.
- `include/mcr/simulation/fun_destruction_effects.hpp`: `fun_render_anchor` (pos minus forward times the model centre), `fun_destruction_effect_slot` (tick parity), and `spawn_fun_destruction` (burst, then the world effect).
- `include/mcr/simulation/fun_projectile_impact_effects.hpp`: slot definitions for 14 (4 ticks per frame, 22 frames) and 24 (4, 25), both one-shot.
- `CombatScenario` step 5: after `FunVehicleLifecycle::post_step` for a destroyed participant, the burst and the effect use the render anchor stored at the end of the previous tick (`Participant::render_anchor`). This reproduces the Original's pre-teleport anchor in both captures. Without a shared cosmetic state the burst uses a local LCG.
- Fun drive loop: the same call sits right after `fun_lifecycle->post_step`, before the low-health latch (the Original evaluates the latch at `0x420653`, after the destroyed loop). It uses the current pose as the anchor (approximation, not verified). Tick index: `state.tick - 1`, the same convention as the destruction cue.
- Tests: `tests/fun/fun_destruction_effects_test.cpp` (ctest `fun-destruction-effects`, no asset data) pins the 499 and 584 end states, the 8 and 9 spawn counts, the tick-parity slot, the record fields and the countdown after one update.

### Pickup stream and existing pins

Pickup replacement (`FunRefillWorld::replace`) takes the objective stream (`FunGameplayRng`, FUN_0044ec20, `0x46f1ec`), not the cosmetic LCG (`0x470c4c`). The burst and the vehicle-hit draw use only the cosmetic stream, so the two cannot reorder each other. `ctest --preset dev` (132 tests, one asset-gated skip) and `ctest --preset core` (125 tests) pass after the change.

### Open after round 22 (items 1, 2, 4 and 5 closed in round 23 below)

1. Slot 14 y offset (0.0144) and the model used for the Original's P0 anchor. Closed (round 23): the Original's P0 is model 0.
2. Cluster fragment draw at 697 (`mcr13-x2-cluster-frag-pix-a`) not replayed with the seed. Closed (round 23).
3. The Original's pre-race draws at tick -1 are not reproduced natively; the replays seed the state directly.
4. The render anchor is the previous tick's pose (matches the two captures). The Original publishes the anchor in the render path, so its cadence may differ on the drive loop; the drive loop uses the current pose.
5. Other participants in the drive loop (QA fixtures and hosted cars) do not run the destroyed-pass hook.
6. The 14 particle ring positions and object assignments of the Fun burst are not drawn; debris rendering remains open.

## Model centre, slot 14 y, drive-loop anchor and seeded cluster draw (MCR-13 round 23, 2026-12-11)

Pinned build SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
(`/mnt/asphalt/AsphaltDuell.exe`, checked with `sha256sum`). Disassembly: `analysis/raw/mcr13-combat/text.dis`.

### Model centre and render anchor (observed in x86)

- `FUN_00408110` (`0x408110..0x4081f9`) takes a bounds pointer P and an offset pointer Q, and the scale argument 17.6f pushed by its callers at `0x41fd78` and `0x4228e2`. The scale is `s = 17.6f / 25.6f * 0.88f` (`0x408110..0x408120`). It writes `+0x7cc = s*Q0`, `+0x7d0 = s*Q1`, `+0x7d4 = s*P0`, `+0x7d8 = s*P1` and `+0x7dc = s*(P2+P3)/2` (`0x408168..0x408178`). The contact local points subtract `+0x7dc` at `0x4081c4..0x4081dd` and in `FUN_00408230` (`0x4082ea`, `0x408305`).
- `FUN_00417950` (`0x417950..0x4179bf`) fills P from four integer fields of the model object (`+0x5c`, `+0x94`, `+0x60`, `+0x7c`) times `1/2560` (`0x45c628`), and Q from the header floats `+0x2b8` and `+0x2b4` times `0.1` (`0x45c60c`).
- The model object comes from table `0x22de0`, indexed by the car model index at `+0x23ca4` (`0x4228b4..0x4228b9`; the `0x41fd..` caller uses the same field). The two `FUN_00408110` calls write the car-0 record at `0x234b8`. Car records are `0xbb8` apart (`lea 0x234b8(%esi,%eax,8)` at `0x421631`, `0x4217fd`). The producer of the four integer bounds (`+0x5c..+0x7c` in the model object) is not located in `0x417ae0..0x428200`, so the per-model derivation is inferred from the native formula (see the table).
- `FUN_0040b9c0` writes the render anchor `+0xb68` at `0x40bada..0x40bb17`: `anchor_k = float(float(pos_k) - float(forward_k) * (+0x7dc))`, with the pairs `(+0x6f8+8k, +0x750+8k)` loaded at `0x40baed..0x40bb02`. The `fstps` of pos and forward before the multiply make the rounding explicit. The pairing (position at `+0x6f8` and forward at `+0x750`) is inferred from the readers and the nitro header.
- Other `+0x7dc` readers include `0x40e993..0x40e9cf` and the loops at
  `0x421638..0x42165d` and `0x421804..0x421829`. The camera path overwrites
  the local origin using the double inputs after the attachment pass.
- Consumers that do not use the centre: the plume source (`0x4094c3..0x409508`, `0x40b0ff..0x40b3ee`) and the Nitro block (`0x40bebd..0x40c0f8`) read position `+0x6f8` and matrix columns 0 to 2 at `+0x56c..+0x574`. `FUN_004250e0` (`0x4250e0`) zeroes the matrix translation column (`+0x578`, `+0x588`, `+0x598` are 0; nothing later writes them). The Nitro origin is the position, not the anchor. The `fun_nitro_flame_emitter.hpp` note that column 3 is the render origin offset is wrong and is corrected in this round.
- Native consumers of `field_7dc` include `fun_render_anchor` (explosion sprite),
  `original_attached_effect_position`, `original_race_shadow_pose` (shadow
  height) and `transform_original_vehicle_contact_anchors`. The [Versus comparison](MCR-14-RESULTS.md#crash-and-hud-comparison)
  checks two attachments that retain the last rendered origin after
  destruction. General shadow and Fun attachment timing remains open.

### Per-model centre (native, asset-pinned)

`original_model_contact_anchors` on the canonical DAT. The variant changes only the colour resource; both variants give the same bits (`tests/fun/fun_model_centre_asset_test.cpp`, ctest `fun-model-centre-local-asset`, skips with status 77 without the DAT).

| Model | Variant 8 resource | `field_7dc` bits | Value |
| ---: | ---: | --- | ---: |
| 0 | 274 | `0x3d3e3646` | 0.0464384779 |
| 1 | 287 | `0x3d4c3f7e` | 0.0498652384 |
| 2 | 261 | `0x3d2cc9bb` | 0.0421845727 |
| 3 | 300 | `0x3d3c46a8` | 0.0459658206 |
| 4 | 313 | `0x3d794290` | 0.0608544946 |
| 5 | 352 | `0x3d421581` | 0.0473837890 |
| 6 | 326 | `0x3d701064` | 0.0586093813 |
| 7 | 339 | `0x3d864f5d` | 0.0655810609 |

### Slot 14 y offset: closed by the replay's model setup (observed)

- The Original's P0 in the standoff runs is the default car, model 0. `fun_standoff_run.py` has no model option, and the seed's second field per driver is the emblem (`seeded_profile`), not a car. The round 22 replay used `--model0 4`.
- The implied Original centre is `pos y - anchor y = -2.4392135 - (-2.4856520) = 0.046438`, equal to the model-0 value above. The model-4 value (0.0608545) produced the 0.0144 difference.
- Re-run, `mcr13-x2-slot14-pix-a`: `fun_pair_compare.py ... --model0 0 --weapon 0 --rounds 1 --model1 0 --fire-tick 504 --hold-until 510 --end-tick 549 --pose-at` with `FUN_PAIR_PROJECTILE_RNG=3539360597`. Slot 14: 5 of 5 snapshot records match exactly (positions included, max difference 0.0). `COSMETIC,499,3539360597,3566475267` matches the Original. Projectile and P0/P1 compares: max difference 0.0.
- Same model correction for the other seeded replays: `mcr13-x2-quantum-kill-pix-a` (`--model0 0 --weapon 7 --end-tick 620`) now matches slot 24 and slot 20 (8 of 8 records exact, slot 24 included in the compare); its projectile `z` mismatch at tick 511 (0.01 with model 4) is gone (max difference 4.9e-9). `mcr13-x2-mg-hit-pix-a` (`--model0 0`) is unchanged (`COSMETIC,528,3539360597,159719620`, 4 of 4 records exact).
- The cluster owner in `mcr13-x1-cluster-frag-a` is model 6 (the route steps P0's selector), so that replay keeps `--model0 6`.

### Cluster-fragment hit draw at 697 (replayed with the seed)

`fun_pair_compare.py analysis/raw/qa-harness/mcr13-x1-cluster-frag-a --model0 6 --weapon -1 --rounds 0 --model1 0 --fire-tick 504 --hold-until 504 --end-tick 760 --collision`, with `FUN_PAIR_PROJECTILE_RNG=3539360597`. Native: `COSMETIC,697,3539360597,159719620`, the Original's state transition (value 2437, the vehicle-hit draw at `0x412691`). All 15 impact records match (9 slot-12 records at 612 to 702 and 6 slot-13 records at 697 to 705), the projectile compare maximum difference is 4.995e-9. The `--collision` form starts both cars at their pre-call poses; the earlier invocations without it drew at 679 or 688 (start pose, not the draw, was wrong).

### Drive loop, QA and hosted destroyed passes (implemented; build and unit tests only)

- `run_fun_destroyed_pass` (`include/mcr/simulation/fun_destruction_effects.hpp`) is the one destroyed pass for the local car (`src/app/native_original_drive_loop.cpp`), `FunQaStationaryParticipants::post_step` and `FunExtraFrontHost::post_step`. It runs after each car's lifecycle `post_step`, uses the anchor stored at the end of the previous update, and stores the current anchor. The drive loop passes `state.tick - 1` as the coordinator tick. Burst and explosion run only when the cosmetic state and effect pool are given.
- The local latch now runs after the QA and hosted destroyed passes (`0x420653` follows the destroyed loop). Consequence: the QA and hosted low-health latches of the same update precede the local latch. The Original's order between separate cars' latches is not verified.
- Anchor rounding follows the x86 order: `float(pos)` and `float(forward)` before the multiply, as in `original_attached_effect_position`.
- Not captured: no headless run destroys a QA fixture or hosted car, because the drive loop needs an SDL window (build-checked and unit-tested only, `tests/fun/fun_destruction_effects_test.cpp`).

### Open after round 23

1. Centre for models other than 0 against the Original: no capture uses a non-default P0. The producer of the model object's bounds fields (`+0x5c..+0x7c`) is not located, and the car-record centres other than car 0 (stride `0xbb8`) are not decoded.
2. Attached-effect and shadow timing: native uses the current pose, the Original reads the stored `+0xb68` anchor.
3. The drive-loop destroyed pass for QA and hosted cars is not captured.
4. The pre-race tick -1 draws remain seeded; particle ring positions and object assignments for Fun are not drawn.

## Not verified and remaining

1. Pixels: the terrain expiries and the ID 9 fragment hits on a moving car are not pixel-compared. The round-21 blits cover the mine, EMP, cluster, MG and kill records listed above.
2. RNG: the seeded replays cover the vehicle-hit draws (including the cluster fragment at 697, round 23) and the destruction bursts (D-42). The drive-loop QA and hosted destroyed passes are not captured. The cosmetic cue draws are covered in `MCR-13-COMBAT-PRESENTATION.md`.
3. The native game's own fire-to-spawn latency (the pair replays were calibrated to the Original's spawn tick 504).
4. ID 9 (Original capture) and ID 6 lifetime expiry (Original capture).
5. Attached-effect motion for a moving victim, and pool saturation at 140 entries.
6. Mine, EMP mine and cluster emitters (`0x40fcd5..0x410219`, `0x420341`, `0x423005`, `0x423065` callers).
7. Explosion-difference pixels after Original 531 (only raw RGB565 counts exist for 532, 536 and 545), and native explosion frames 14 to 18.
8. The 570-pixel native-only change at tick 427 in the Missile fixture.
