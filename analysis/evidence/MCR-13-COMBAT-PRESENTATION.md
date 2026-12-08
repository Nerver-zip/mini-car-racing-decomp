---
title: "MCR-13 combat presentation cues (static sound inventory)"
summary: "Static x86 inventory of the sound resource keys used by Fun combat presentation in the pinned executable: enqueue call sites, the per-weapon fire table, rear and pickup definition rows, loop records, the portable cue table and the native wiring. Runtime-only and unresolved keys are listed separately."
category: evidence
status: current
tags:
  - evidence
  - combat
  - audio
  - presentation
  - mcr-13
---

# MCR-13: combat presentation cues (static inventory)

- Investigation date: 2026-12-07. Static analysis only: no Wine, Xvfb, GUI or
  original runtime was started. Runtime values below are cited from existing
  logged evidence (`audio_events.txt` runs in
  [FUN-MODE-RULE-STATIC.md](FUN-MODE-RULE-STATIC.md)); they are not re-captured here.
- Pinned executable SHA-256:
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (checked against `original/asphalt-duell/AsphaltDuell.exe`).
- Archive: local `extracted/asphalt-duell/datfile.dat`, SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. Keys were
  looked up in the metadata catalog [datfile-catalog.json](datfile-catalog.json);
  no DAT payload was decoded for this note.
- Method: `objdump -d --no-show-raw-insn` of the PE `.text` into the ignored
  `analysis/raw/mcr13-combat/text.dis`; `analysis/scripts/mcr13_combat_callsites.py`
  attributes each `call 0x443e10` to its enclosing function using the body ranges in
  [functions.json](../inventory/functions.json) and extracts the last pushed
  immediate (the first argument). Remaining code was read with the same
  disassembly. Addresses are RVAs; `0x443e10` is `FUN_00443e10`, the sound queue
  entry (first argument = resource key).

## Results

- **Enqueue sites.** `0x443e10` has 42 direct call sites. 32 pass a literal key:
  20 are combat or race-event keys (countdown 360 and green 361 are race-only and
  outside the cue table), and 12 are garage/frontend keys 192-197
  (`FUN_0044aae0`, `FUN_00447390`, `FUN_0041d5f0`), outside this scope. The other 10 pass a
  key from a table or register: `0x40b43a` (FUN_0040aef0, table 371-378), `0x40f8f0`
  (placement), `0x40fedc`, `0x40ff7f`, `0x4100f5` (FUN_0040fcd0), `0x4101ef`
  (FUN_004101c0), `0x4117ab` (fire table), `0x4126d4` and `0x412960` (impacts,
  FUN_00412650 and FUN_004128f0), and `0x420d66` (FUN_004201b0; key 422 is pushed at `0x420d26`, the flag-capture key, resolved 2026-12-08).
- **Fire sounds are table-driven.** `FUN_00411390` writes a stack table of keys
  and reads it with `mov 0x38(%esp,%eax,4)` (`0x4117a3..0x4117ab`). The table
  base is body offset `+0x34`, so entry `W` is at `+0x34+4W`. Stores are at
  `0x4113cf..0x4113f7` (`0x41139a`, `0x41139e`, `0x4113a2` and `0x4113a6` also
  store 379 in the working slots before entries 0-4 are overwritten).
  Stored entries are 0, 1, 2, 3, 4, 7 and 8 (immediates) and 1, 3, 5, 6 (379, from the
  first four stores at `0x41139a..0x4113a6`). Those four stores run before `push %esi`
  and `push %edi`, so their offsets are 8 bytes lower than the later stores: `0x40(%esp)`
  and `0x44(%esp)` are entries 5 and 6, not 3 and 4 as the earlier reading assumed. No
  later store overwrites entries 5 or 6, so Swarmer (5) and EMP-missile (6) fire key is
  379 (static; resolved 2026-12-07). The read at `0x41179f` uses `arg5`, the weapon ID,
  as its index. See [MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md) for the
  edge routine that shares this pass.
- **The fire index is the slot word.** The index read at `0x4117a3` is the slot word
  at `+0x910`, written from the weapon definition row index by `FUN_0040cea0` at
  `0x4221ba` and `0x422c2b` (callers `0x42246a` and `0x422854` pass -1). The chain is
  proven for IDs 0, 1, 2, 3, 4, 7 and 8. The slot writer is traced from these two
  stores only; other writers of `+0x910` were not searched exhaustively.
- **Impact keys are table-driven.** `FUN_00410860` fills two manager tables: vehicle
  hit rows at `manager+0x60e0` (16 bytes per weapon id, 4 entries) and terrain rows at
  `manager+0x61a8` (28 bytes per id, 7 entries). Entries are copied from stack words
  written with `movl` immediates or register moves. Counts are `manager[0x6180+4*ID]`
  (vehicle) and `manager[0x62c0+4*ID]` (terrain): 4 and 7 variants for ID 0, one entry
  for IDs 1-9. The vehicle read is at `0x4126d4` in `FUN_00412650`; the terrain read is
  at `0x412952`. Both index with `floor(LCG15 * count / 32768)` in the original's
  x86 arithmetic, emulated exactly by `front_impact_variant_index`. The emulation
  differs from the plain floor at edge values: LCG15 = 32767 with count 1 gives index
  1, one past a single-entry row. The original draws one LCG value per impact even for
  single-entry rows; the native does not, so the shared cosmetic stream differs.
- **Rear and pickup sounds are definition rows.** `FUN_0040f060` writes 32-byte
  rows whose stack bases step by `0x20`. The placement key is at `+0x14`: it is read
  at `0x40f8e5` in `FUN_0040f630`, which enqueues through `0x40f8f0`. The contact key
  is at `+0x18`: it is read after `shl $0x5` at `0x40fedc`, `0x40ff7f`, `0x4100f5`
  (`FUN_0040fcd0`) and `0x4101ef` (`FUN_004101c0`). Rows 0-2 (mine, oil, glue) follow
  the order that the logged runs confirm; rows 3 and 4 (EMP, cluster) are assigned by
  order and are inferred.
- **The row bytes `+0x31` and `+0x32` do not select sounds in the pinned code.**
  No load of these offsets from the weapon-row base exists in the analysed routines.
  The single displacement-`0x31` load with an index (`0x413ea3`, `FUN_00413e40`) reads
  a different per-vehicle table. The earlier task premise is therefore not supported.
- **Sprite references (rear objects).** `FUN_0040f060` stores DAT 357 effect ids
  `40, 50, 51, 41, 42` (`0x40f44f..0x40f467`) and `121, 122` (`0x40f47f..0x40f487`).
  The first five are the rear-object banks already decoded for D-18. The fire and
  front-projectile sprites were not recovered in this pass.

### Weapon-by-weapon inventory

| Item | Fire / placement key | Impact or contact key | Status |
| --- | --- | --- | --- |
Impact columns give the vehicle-hit key (`FUN_00410860` manager+0x60e0 rows) and the
terrain key (manager+0x61a8 rows, not emitted by the native front world).

| ID 0 Standard machinegun | 383 (`FUN_00411390` table[0]) | vehicle 384-387 (4 variants); terrain 388-394 (7 variants) | fire proven, wired; vehicle impact variant drawn from the cosmetic LCG, not wired |
| ID 1 Homing missile | 379 (table[1]) | vehicle 381; terrain 382 | fire proven, wired; vehicle impact proven, wired |
| ID 2 Plasma | 395 (table[2]) | vehicle 396; terrain 397 | fire proven, wired; vehicle impact proven, wired |
| ID 3 Missile | 379 (table[3]) | vehicle 381; terrain 382 | fire proven, wired; vehicle impact proven, wired |
| ID 4 Laser | **398** (table[4]) | vehicle **399** (logged twice, `0x4126d4`); terrain 400 | fire **logged** at `0x4117ab` (ticks 558, 576): wired; impact logged and proven, wired |
| ID 5 Swarmer | 379 (table[5], `0x4113a2` pre-push store) | vehicle 381; terrain 382 | fire proven (static), wired; vehicle impact proven, wired |
| ID 6 EMP-missile | 379 (table[6], `0x4113a6` pre-push store) | vehicle 396; terrain 397 | fire proven (static), wired; vehicle impact proven, wired |
| ID 7 Quantum torpedo | 401 (table[7]) | vehicle 403; terrain 397 | fire proven, wired; vehicle impact proven, wired |
| ID 8 Disruptor | 405 (table[8]) | vehicle 406; terrain 397 | fire proven, wired; vehicle impact proven, wired |
| ID 9 Cluster fragment | none (spawned by cluster expiry, not by the trigger) | vehicle 409 (logged); terrain 409 | wired (`rear_explode`) |
| Mine (definition 0) | 408 placement (`+0x14`) | 409 contact (`+0x18`, `0x40f0b3`) | static, logged; wired |
| Oil (definition 1) | 410 (`0x40f0ec`) | 411 (`0x40f0f7`) | static, logged; wired |
| Glue (definition 2) | 412 (`0x40f12c`) | 413 (`mov %ebp`, `0x40f137`) | static, logged; wired |
| EMP mine (row 3, inferred row) | 408 (`%esi` = 0x198 from `0x40f073`, unchanged at `0x40f16c`) | **-1** (`%ecx` = 0xffffffff from `0x40f082`, unchanged at `0x40f173`); `FUN_00443e10` returns at `cmp $-1` (`0x443e15`), so silent | placement static and wired (`rear_drop_mine`); contact silent in the original and native (`fun_rear_mine_world.hpp` case 3 pushes no impact position). The EMP loop 415 is wired (see below) |
| Cluster mine (row 4, inferred row) | 408 (`%esi`, `0x40f1ac`) | 409 (`0x40f1b3`) | placement and contact static; wired via `rear_drop_mine` and `rear_explode` |
| Ammo Up | 419 contact (row base `0x1c4`, `0x40f3c7`) | 419 logged (`0x4100f5`, tick 188) | wired (`ammo_pickup`) |
| Armor Up / Repair | 420 contact (row base `0x1a4`, `0x40f383`) | 420 (repair pickup per [FUN-MODE-RULE-STATIC.md](FUN-MODE-RULE-STATIC.md)) | wired (`armor_pickup`) |
| Nitro | loop 380 (`FUN_0040c150`, `0x40c16f`) | logged 380 | wired (existing loop) |
| EMP | loop 415 (`FUN_0040c150`, `0x40c223`) | logged 415 | wired (existing loop) |
| Jumpjet | 366 (`FUN_0040aef0`, `0x40b2d0`) | logged 366 | wired (existing) |
| Empty weapon | 414 (`FUN_0040aef0`, `0x40b129`, `0x40b218`) | logged 414 | wired (existing) |
| Shield (protection) | 416 (`FUN_0040ef00`, `0x40ef4c`; `FUN_0040e5a0`, `0x40e651`) | logged 416 | wired (existing) |
| Destruction | 364 (`FUN_0040d380`, `0x40d3d5`, positional) | logged 364 at tick 577 | **wired now** in the Fun path |
| Car-to-wall / car-to-car | 368 (`0x409da7`, `0x40e43e`) | existing barrier path | existing |
| Attack Bonus | 422 (`FUN_0040eb50`, `0x40ebe8`) | - | wired |
| Keep periodic | 424 (`FUN_004201b0`, `0x42097e`) | - | wired |
| Pickup placed | 423 (`FUN_00422e00`, `0x423047`) | - | wired |

Banners (`Ammo up!` `DAT 234`, `Armor up!` `DAT 239`, `Attack Bonus!` `DAT 236`, combo digits `DAT 224`)
come from [FUN_0043d5a0](../../docs/FUNCTION_MAP.md) as already documented. Their resource
immediates were not located in this pass, so they are not re-verified here.

## Unresolved keys

- Hazard D3 (type-2 hazard hit sound, FUN-DAMAGE note D3): resolved as no hazard key.
  `FUN_0040e550` pushes a 20-point damage request (`push $0x14`, `0x40e564`) with `[+0xaa4]`
  to `FUN_0040ef00` (`0x40e566`). That routine enqueues only key 416 (`0x40ef4c`), and only when
  the shield flag `+0xb8c` is set and the request is in 16..999; otherwise it returns with no sound.
  `FUN_0040e550`'s other call, `FUN_00451f30`, was not decoded for sound. The table site `0x40b43a`
  is not the hazard. No hazard key is wired.
- Terrain impact keys (manager+0x61a8 rows): the key of each single-entry row (IDs 1-9)
  is proven. The emitter `FUN_004128f0` needs an expiry reason (ground, edge or lifetime),
  decoded in the section below. `FunFrontProjectileWorld` reports that reason per shot
  (round 10), and the live drive loop calls `emit_terrain_expiry_cues` (round 11).
  `terrain_impact_sound_for_expiry` holds the original's policy. See
  [MCR-13-TERRAIN-COVERAGE.md](MCR-13-TERRAIN-COVERAGE.md).
- Vehicle impact ID 0 (384-387): the variant is drawn from the cosmetic LCG
  (`0x470c4c`), whose draws are shared with other effects and not fully traced. Not
  wired.
- Fire IDs 0-3 and 5-8 (wired): the index chain is proven, but the slot writer is traced
  only from `FUN_0040cea0`'s two call sites. IDs 5 and 6 use the same chain, which is not
  separately logged. Audible playback of these keys is not checked.
- `0x40aef0` table (`0x40b3cb..0x40b427`, read at `0x40b42f` from the signed word `+0xb58`,
  written at `0x407d2a`): the stores give key 371 (slot `0x54`, index -1), 372 (`0x58`, index 0),
  373 (`0x5c`, 1), 374..378 (`0x64..0x74`, indexes 3..7). Index 2 (slot `0x60`) is written
  only from a register at `0x40b293`, on another path, so its key is not constant here. The
  writer's source and the triggering event are not established. Not wired.
- `FUN_0040c9f0`: `push $0x16a` (`0x40cc9d`, key 362) is enqueued positionally at `0x40cca2`.
  The returned handle is kept, and its volume is set each tick by `FUN_00443fc0`
  (`0x40cce8`, `0x40ccf5`). It is a tracked sound, not a one-shot, so it is not wired. The shared
  call at `0x40cd58` plays key 363 (finish, `0x40cd1a`) or 419 (`0x40cd4d`).
- Row base `0x124` contact key 418 (`0x40f1f7`) and row base `0x1e4` contact key 421
  (`0x40f404`): contact fields (`+0x18`) of definition rows written by `FUN_0040f060`, in the same
  32-byte layout as the mine, oil, glue and pickup rows (bases `0x124`, `0x1a4`, `0x1c4`, `0x1e4`).
  Which item each row defines was not established in this note. Round 16 identifies row `0x1e4` as definition 11, the
  CTF and Keep flag (kind 23), and key 421 as its contact key (`MCR-13-ROUND16-NATIVE.md` section 2).
- Key 417 (`FUN_0040c150`, `0x40c25d`, labelled "extra" in the function map): a persistent loop
  record created through `0x443d40` with volume 0xff and flag 1. The argument pattern is the one
  verified for 380 at `0x40c16f` (coordinates `0x501502f9` twice, flag 1, rate `0x5622`, volume
  `0xff`, then the key). The state that starts it is not established.

## Cross-check with the catalog

The catalog lists 425 resources, including every key 360-424 used here. The
offset and length of each key are read from `datfile-catalog.json`. Keys 362 and 422 share a length
(41692) but not contents, so no sharing is claimed. Key 366 is `RIFF/WAVE`; the rest are
raw PCM handled by `decode_original_pcm_u8`.

## Portable table and wiring

- Table: `include/mcr/audio/combat_cues.hpp`, `src/audio/combat_cues.cpp`. Keyed by
  cue identity; each row has a key, status and address evidence. Front fire rows
  (`kFrontFireRows`) and front impact rows (vehicle and terrain, `kFrontImpactRows`,
  `kTerrainImpactRows`) carry the same status vocabulary. `wired_sound_for` returns a
  key only for `static_call_site`, `static_loop_record`, `static_definition`,
  `static_table_observed` or `static_table_proven`. `static_table_variant` (several
  variants, cosmetic LCG) and `static_table_inferred` are not wired. Impact keys are
  wired only for single-entry rows. `SoundId::laser_fire = 398` was added; the viewer
  preload list also includes the new fire and impact keys 379, 381, 383, 395, 396,
  399, 401, 403, 405, 406 (and 409 already present).
- Event list and emitters: `include/mcr/simulation/combat_cues.hpp`,
  `src/simulation/combat_cues.cpp`. A bounded `CombatCueLog` (64 entries, overflow
  counted); emitters are read-only and a null log is the default-off consumer.
- Native consumers: `src/app/native_race_viewer.cpp` (`play_cues`, rear, refill and
  hit callbacks; key 398 added to the preload list), and
  `src/app/native_original_drive_loop.cpp` (front fire from the ammunition drop of each
  slot, destruction from the Fun death transition). Gameplay code and
  `FunFrontProjectileWorld` are unchanged.
- Behaviour: rear, refill and hit cues keep their keys, order and positions.
  New audible effects: Laser fire (398), front fire for IDs 0-3 and 5-8 (wired keys
  383, 379, 395, 379, 379, 379, 401, 405), vehicle impacts for IDs 1-9 except 0 (381, 396, 399,
  381, 403, 406, 409), and the Fun destruction cue (364). Only accepted (not blocked)
  vehicle hits emit an impact. Gameplay rules are unchanged. Hosted extra front worlds
  (`FunParticipantFrontCombat`, `FunExtraFrontHost`) are shared with CombatScenario and
  the drive loop; they emit no cues by default.

## Terrain impact expiry reasons (2026-12-08, static)

The emitter `FUN_004128f0` (`0x4128f0`) takes the slot index as its argument, reads the
weapon id at record `+0x320` and the position at `+0x2f8`/`+0x2fc`, draws one LCG value
(count `manager[0x62c0+4*ID]`, 1 or 7) and enqueues the terrain row through `0x412960`. It has
three callers, one per expiry reason:

| Reason | Call site | Routine | Condition (decoded) | Emits |
| --- | --- | --- | --- | --- |
| ground | `0x412410` | `FUN_00412190`, called from `FUN_004117c0` at `0x4118c5` while the countdown `+0x326` is >= 0 | the sampled ground height `h` (`FUN_0044cf80`, stored at `+0x314`) is greater than the projectile z word (manager `+0x300+48k`; `fcomps` at `0x412403`, the x87 direction read from `test $0x41`) | terrain row, then `+0x326 = -1` |
| edge | `0x412e35` | `FUN_00412ad0`, called from `FUN_004117c0` at `0x4118a2`, before the ground pass | reached on the edge-hit path (`0x412dbf..0x412de3`): the edge flag byte `+0xd` (bit 0x2) and the branch at `0x412cc7` select it. The full predicate is not decoded here; the reflection block subtracts the step, then emits | terrain row, then `+0x326 = -1` |
| lifetime | `0x4125f1` | `FUN_004125c0`, called from `FUN_004117c0` at `0x411b22` once per tick | `decw +0x326` each tick. The call is made only for a negative word and weapon id 6 (`cmpb $0x6`, `0x4125e8`). The record is then removed | terrain row for ID 6 only |

Native status (round 10, 2026-12-08): `terrain_impact_sound_for_expiry(reason, weapon_id)` returns the
single-variant terrain key (ground and edge: IDs 1-9 give 382, 397, 382, 400, 382, 397, 397, 397, 409;
lifetime: only ID 6, 397; ID 0 is silent because its seven variants are not reproduced).

- `FunFrontProjectileWorld::expired()` reports one event per expired shot, `{slot, weapon_id, position,
  reason}`, with reason `ground`, `edge`, `lifetime` or `other` (out of bounds and vehicle hits). Each shot gets
  at most one reason, the first cause in the per-shot order: edge, then ground, then the countdown (which
  runs after the passes, as `FUN_004125c0` does).
- Weapon 6 (EMP-Missile) is special: `emit_terrain_expiry_cues` adds a second, lifetime terrain event for every
  expired weapon-6 shot, after the edge and ground events. That models the original's sweep (`FUN_004125c0`
  calls the emitter for a negative countdown with weapon id 6), which runs after the ground or edge routine has
  set the countdown to -1. The native also adds it for out-of-bounds and vehicle-hit removals of weapon 6; whether
  the original's sweep emits for those removal paths is not decoded (open).
- `simulation::emit_terrain_expiry_cues` turns those events into `terrain_impact` cue events with the
  reason set. `CombatScenario::set_cue_sink` (opt-in, default off) routes them to a `CombatCueLog`.
- Wired (round 11): the live native drive loop (`src/app/native_original_drive_loop.cpp`) emits the owner's
  terrain expiry events after each front update, and the hosted cars' events after their step, through
  `emit_terrain_expiry_cues`, when a consumer is set. The race viewer routes them with
  `simulation::route_cue_events` (`sound_for_cue_event`: terrain events by expiry reason, other cues through
  `wired_sound_for`) and preloads every key from `audio::combat_playable_keys()`, which includes the
  terrain keys 382, 397 and 400 that the preload list lacked before. The emission is on by default, the
  same as the other wired cues: the ground and edge rows are static table proofs with a call-site and
  reason decode, and the only unproven sub-case is the weapon-6 lifetime event for a shot removed by the
  bounds or a vehicle hit (see the caveat in D-34). No audible playback has been observed.
- Audio policy: `terrain_impact_sound_for_expiry` is unchanged. The lifetime key is wired for weapon 6 only, and
  the native emits it for every removed weapon-6 shot (see the weapon-6 note above).
- Evidence: `tests/fun_projectile_expiry_test.cpp` (asset-free cases and an asset-gated check against
  the stored captures for EMP edge plus sweep, plasma and disruptor ground, and the missile edge). Five
  stored captures agree with the original's routine per expired shot.
- Not verified: the ID-6 sweep emission and the ground-plus-lifetime double emission are decode-only; no
  live run of a terrain cue; the native draws no LCG value for single-variant rows, so the shared cosmetic
  stream still differs from the original (see the impact notes above).

## Key defaults and the second local participant (2026-12-08, static)

`FUN_00429c10` (`0x429c10`, called from `0x4257d0`) initialises per-player key records (12 bytes:
`{0, key, enabled}`). Four slots of four direction records (`0x3780` block) and four slots of five
action records (`0x3690` block) start unbound (key `0xfffff2fb`, flag 0). The defaults at `0x42a000`
write slot 0 only:

- Direction records 0-3: right `0xcd`, up `0xc8`, left `0xcb`, down `0xd0` (DirectInput codes, the arrow keys).
- Action records 0-4 (`0x3694+12k`): `0x1d` (LCtrl), `0x38` (LAlt), `0x2a` (LShift), `0x2c` (Z), `0x2d` (X).
  The roles of the action records are not stated by the table; the native frontend assigns them
  (`keys[6..8]` front guns, `keys[5]` rear, `keys[4]` extra), which is not verified here.

So the original ships no second-player keyboard default. The live drive loop therefore takes a second
mapping only from its caller (`NativeOriginalDriveLoopOptions::local_fire_participant`, the opt-in
in DEVIATIONS D-33): three front fire keys for a live-fire hosted spec with the same id. The hosted car is a
fixed-pose shooter and target. Its drive and rear keys are not mapped.

## Verification

- 2026-12-08 static pass (no Wine, Xvfb or GUI): the terrain expiry sites, the hazard path, the
  `0x40aef0` table, `0x420d66`, keys 362, 417, 418 and 421 were re-decoded from the pinned binary with
  `objdump --start-address` (linear sweep desynchronises before `0x412190`). `combat-cues` adds the
  expiry-policy test. `fun-participant-combat` adds the live-fire host test. Dev and core ctest
  pass with the Wine, renderer and viewer tests excluded.
- 2026-12-08 round 10 (no Wine, Xvfb or GUI): `fun-projectile-expiry` (asset-free) and
  `fun-projectile-expiry-local-asset` (against the stored captures) pass. Dev ctest passes all 99 tests with the
  forbidden patterns excluded (`native-race-projection-local-capture` skipped); core ctest passes 96 with the same
  exclusions (`msd-local-asset` disabled in the core preset).
- 2026-12-08 round 11 (no Wine, Xvfb or GUI): terrain cues wired through the live loop and the viewer's preload.
  `combat-cues` checks the routing with a recording consumer (asset-free). Dev and core ctest pass 99 of 99 and
  96 of 96 with the display-backed tests excluded (see `MCR-13-PR-DESCRIPTION.md`).
- Not verified: audible playback of any key; the loop is not run (no SDL window), so the
  live second participant is covered only by the host tests and a clean build.

- 2026-12-07 static pass: `combat-cues` (`mcr_combat_cues_tests`) asserts nine fire rows
  (IDs 0-8, with 5 and 6 = 379) and the proven-status policy. No runtime playback of 379
  for Swarmer or EMP-missile has been observed; the key is static.

- `mcr_combat_cues_tests` (`combat-cues`): table coverage, fixed keys against the static
  evidence, fire and impact policy, impact table values against the static evidence,
  the variant-index emulation at edge values, log bounds, null consumer, rear, hit,
  refill and fire ordering, and positions. Deterministic; no assets.
- `mcr_fun_participant_combat_tests` (`fun-participant-combat`): trigger edges, wrapper
  equivalence with a direct world over 120 ticks, empty host, hosted fire and hits
  matching a direct run, and spec validation.
- `dev` preset build (134 steps, no errors) and `ctest --preset dev`: 96 tests; 95 passed
  and one local-asset test was skipped. `inventory-audit-check` failed once while
  `FUNCTION_MAP.md` was being edited during the run and passed on rerun after the audit
  was regenerated. `core` preset: 89 tests, all passed (`msd-local-asset` disabled,
  `native-race-projection-local-capture` skipped). `check_docs.py` passes;
  `mcr_preservation_audit.py --check` reports current artifacts.
- The 33-session Fun smoke matrix was not re-run (no Wine or Xvfb runs in this pass).
- Not verified: audible playback, timing, loudness and sample decoding of key 398
  against the original; that a shot and a refill in the same tick produce one fire cue
  (the decrement is netted by the refill); the index-to-weapon mapping beyond the one
  logged Laser value. The destruction position uses the same car coordinates as the
  jumpjet cue; the mapping of the two floats in the original call is inferred from
  the pushes at `0x40d39b..0x40d3d5`.

## Reproduction

```sh
objdump -d --no-show-raw-insn original/asphalt-duell/AsphaltDuell.exe > analysis/raw/mcr13-combat/text.dis
python3 -I analysis/scripts/mcr13_combat_callsites.py \
  --dis analysis/raw/mcr13-combat/text.dis \
  --functions analysis/inventory/functions.json > analysis/raw/mcr13-combat/callsites-443e10.json
```

## Round 17 addendum (native, 2026-12-08)

- Key 417 (hazard loop): the Original loop log of `mcr13-r13-haz46-audio-a` shows the loop playing (flags `0x20`, read as
  playing) on ticks 540 to 563, 24 ticks after the type-2 hit at 539, with gain 255, pitch 1 and looping; the
  `mcr13-r13-haz46-parked-a` run matches the presenter from tick 500. The native presenter reproduces both windows
  (`test_hazard_loop_matches_original_windows`). Audible output is not observed.
- Type-2 hazard contact: the Original enqueue at tick 539 carries `id=-1` (no key), so the contact plays no sound.
- Keys 362, 368, 421 and the terrain keys: no Original audio record exists in the checkout. Their routing, volume, gain and
  loop policy are tested offline (`combat-audio-playback`) and on the canonical DAT (`combat-audio-local-asset`).
- Details and the partial-row audit: `MCR-13-ROUND17-NATIVE.md`.

## Round 25: observed Plasma ground-impact request

Prepared two-driver capture `mcr13-r25-plasma-ground-audio-a` repeats the world-47
lateral Plasma setup of [terrain round 22](MCR-13-TERRAIN-COVERAGE.md#round-22-lateral-plasma-capture-and-telemetry-driven-replay),
with the race audio enqueue hook enabled. The manifest records the canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`, verified hooks,
race entry, runner exit 0 and profile restoration. Telemetry reports course 47; the shim
logs preparation of Plasma ID 2 at tick 499. P1 is parked away from the shot.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r25-plasma-ground-audio-a --buy none --model 0 --world 47 \
  --pose-um 5000000,2200000,269231,1570796,0,1000000 --pose-tick 499 \
  --p0-key 500:620:0x40 --shim FUN_PREPARE_POSE_WEAPON=2 --audio-trace \
  --end-tick 700 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --iso /mnt/asphalt
python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r25-plasma-ground-audio-a --native-bin /tmp/mcr-r19-pair \
  --model0 0 --model1 0 --weapon 2 --rounds 1 --fire-tick 504 --hold-until 619 \
  --end-tick 700 --world 47 --pose-at
```

**Observed:** `audio_events.txt` records fire key 395 at tick 504 from VA `0x4117ab`;
at tick 586 it records terrain key 397 from `FUN_004128f0` (RVA `0x128f0`, enqueue
call VA `0x412960`), at float32 XY (5.0, 5.40031004). The ground hook records the
projectile's expiry at the same tick. The enqueue returns 25; this is an observed sound
request, not proof of audible playback or volume.

**Differential:** the native combat scenario matches health for both participants over
202 rows and projectile state within 2.1e-7. The asset-gated
`tests/fun_quantum_return_asset_test.cpp` also runs this prepared Plasma case through
`CombatScenario` with a cue sink: it checks one ground cue at tick 586, sound key 397,
and XY within 2e-5 of the recorded enqueue. The test passes in dev and core with the
canonical DAT. The comparison does not establish the exact enqueue volume, audible output,
other weapons, terrain impact variants or live frontend integration.

## Round 26: EMP vehicle-hit sweep and cue order

The canonical executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. A direct
instruction read resolves the remaining D-34 question for the ordinary hit and bounds
paths. In `FUN_004117c0` (RVA `0x117c0`), the nonzero definition byte `+0x07` branch
stores `-1` to the projectile countdown at VA `0x4119d2`. The sweep is called at
`0x411b22`; `FUN_004125c0` (RVA `0x125c0`) decrements the signed word at `0x4125dd`,
checks it is negative, and calls the terrain emitter for ID 6 at `0x4125e8..0x4125f1`.
The same `-1` word is set by out-of-world X/Y bounds in `FUN_00411b40` (RVA `0x11b40`,
`0x411ddd` and `0x411dfd`), then the common manager sweep runs. These are static paths;
an out-of-world EMP sound has not been captured.

`mcr13-r26-emp-hit-audio-a` uses a prepared model-0 EMP-Missile, one parked model-0
opponent, world 41 and an audio/contact probe. The manifest records the pinned DAT hash
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`, verified hooks,
race entry, runner exit 0 and profile restoration.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r26-emp-hit-audio-a \
  --buy none --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --pose-tick 499 --p0-key 500:506:0x40 --shim FUN_PREPARE_POSE_WEAPON=6 \
  --audio-trace --contact-probe --end-tick 700 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --iso /mnt/asphalt
python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r26-emp-hit-audio-a --native-bin /tmp/mcr-r19-pair \
  --model0 0 --model1 0 --weapon 6 --rounds 1 --fire-tick 504 --hold-until 505 \
  --end-tick 700 --world 41 --pose-at
```

**Observed:** P1 health changes 60 to 50 and its EMP counter starts at 360 at tick 531.
At that tick the audio trace records, in order, key 396 from the vehicle-impact call
`0x4126d4`, then key 397 from terrain-emitter call `0x412960`. Both have float32 XY
(4.87815475, -2.43921399). The records are enqueue requests, not audible playback.
The native combat replay matches health and EMP mask for 202 rows per participant,
with projectile fields within 4.8e-9. The asset-gated EMP regression now checks the
separate sweep cue on vehicle-hit removal; it passes in dev and core on an earlier
purchased model-4 case.

**Native correction:** the owner drive loop previously delivered expiry cues before its
projectile-hit callback, reversing these two requests. It now delivers the hit callback
before the expiry cues, matching this single-shot ordering. Hosted participants already
delivered their hit callbacks before expiry cues. The viewer target builds; this callback
order has not been exercised in a display-backed race. Simultaneous hits and ground/edge
expiries from different projectile slots may need per-slot interleaving: the native still
batches them. Audible output, volume, bounds-path runtime sound and multi-shot ordering
remain unverified.
