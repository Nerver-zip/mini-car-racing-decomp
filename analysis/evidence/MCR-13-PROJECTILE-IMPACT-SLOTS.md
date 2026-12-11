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
| Mine, EMP mine and cluster visuals (`0x40fcd5..0x410219` emitter family) | Not captured. The mine and cluster runs had empty effect pools at the captured ticks. Open. |
| Pool capacity | The native list caps at 140 entries. Original pool saturation is not compared. |
| Slot 24 (destruction) and slot 14 (ambient) | Observed, not modelled by this list. Slot 24 appears with the Quantumtorpedo kill in `mcr13-t9-quantum-hit-a` (37 records, excluded from the comparison). Slot 14 appears in `mcr13-t2-mg-hit-a` before any hit. |
| Viewer draw | Slot 11 bank (DAT 357 offset 130138, 10 frames) is loaded and drawn in `native_race_viewer.cpp`. No pixel comparison exists for any new slot. |
| RGB565 pixels and RNG consumption | Not measured for these spawns. |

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
- `tests/fun_projectile_impact_test.cpp` (`fun-projectile-impact`): captured timelines for Missile, MG, Homing, Plasma, Quantumtorpedo and Disruptor; the ID 0 gate; the terrain slot table; the terrain expiry filter; MG and Plasma ground terrain timelines.
- `analysis/qa_harness/fun_proj_compare.py`: `compare_impact_effects` (slot-filtered, with the best constant tick offset reported); `fun_pair_compare.py` runs the same comparison for pair replays.
- `analysis/scripts/mcr-fun-frontend-smoke.py`: the EMP impact hit check accepts weapon 3 when the Missile match flag is set.

## Shim research dumps

`analysis/qa_harness/shim/dinput_qa_shim.c` writes four read-only files with `SCENE_DUMP=1`, next to the existing
`scene_effects_*.bin`: `fun_impact_table_<tick>.bin` (a hypothesised block at the coordinate pointer plus `0x44c0 + 0x1ada0`; it was **not** the definition block and read all zeros); `fun_front_ptrs_<tick>.bin` (front-world pointer fields); `fun_impact_ptr_<tick>.bin`
(the 0x1a0-byte block at the pointer `front+0x60d0` and that pointer); `fun_sprite_objects_<tick>.bin` (26 slots). The rebuilt shim DLL SHA-256 is `568c1fb887d5b1431520c271c6a2ba89c73e54ae48c2476abed00a7799f64741` (`shim_dll_sha256` in `mcr13-v-missile-dump-d/manifest.json`).

## Not verified and remaining

1. Pixels (RGB565) of the new vehicle-hit and terrain effects: no explosion-difference comparison has been run for IDs 0, 1, 2, 5, 7, 8 or for terrain expiries.
2. RNG consumption of the spawn path: not instrumented. The cosmetic cue draws are covered in `MCR-13-COMBAT-PRESENTATION.md`.
3. The native game's own fire-to-spawn latency (the pair replays were calibrated to the Original's spawn tick 504).
4. ID 9 (Original capture) and ID 6 lifetime expiry (Original capture).
5. Attached-effect motion for a moving victim, and pool saturation at 140 entries.
6. Mine, EMP mine and cluster emitters (`0x40fcd5..0x410219`, `0x420341`, `0x423005`, `0x423065` callers).
7. Explosion-difference pixels after Original 531 (only raw RGB565 counts exist for 532, 536 and 545), and native explosion frames 14 to 18.
8. The 570-pixel native-only change at tick 427 in the Missile fixture.
