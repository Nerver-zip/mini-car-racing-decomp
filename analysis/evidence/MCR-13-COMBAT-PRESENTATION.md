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
  single-entry rows; the live native projectile cue resolver now advances its separate cosmetic RNG for these calls, though other original callers remain incompletely represented (round 47).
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

| ID 0 Standard machinegun | 383 (`FUN_00411390` table[0]) | vehicle 384-387 (4 variants); terrain 388-394 (7 variants) | fire proven, wired; vehicle and terrain variants use the separate cosmetic RNG in the live projectile path; complete RNG interleaving remains open (round 47) |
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
| Ammo Up | 419 contact (row base `0x1c4`, `0x40f3c7`) | 419 with object XY in prepared `mcr13-r38-ammo-pickup-a` | wired (`ammo_pickup`), positional cue checked; playback unverified |
| Armor Up / Repair | 420 contact (row base `0x1a4`, `0x40f383`) | 420 with object XY in prepared `mcr13-r37-armor-pickup-a` | wired (`armor_pickup`), positional cue fixed; playback unverified |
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
  (`0x470c4c`), whose draws are shared with other effects and not fully traced. The live
  path now resolves the variants and advances its cosmetic RNG; six seeded impacts match
  the original (round 47), but the complete shared stream remains open.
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
  variants) uses a separate draw-based resolver in the live projectile path; `static_table_inferred` remains unwired. The draw-free lookup retains single-entry rows only. `SoundId::laser_fire = 398` was added; the viewer
  preload list also includes the new fire and impact keys 379, 381, 383, 395, 396,
  399, 401, 403, 405, 406 (and 409 already present).
- Event list and emitters: `include/mcr/simulation/combat_cues.hpp`,
  `src/simulation/combat_cues.cpp`. A bounded `CombatCueLog` (2,000 entries, overflow
  counted); the separate projectile resolver consumes caller-owned RNG draws.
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
- Evidence: `tests/fun/fun_projectile_expiry_test.cpp` (asset-free cases and an asset-gated check against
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
`tests/fun/fun_quantum_return_asset_test.cpp` also runs this prepared Plasma case through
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

## Round 27: multi-projectile cue ordering and sweep compaction (static)

The pinned executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (rechecked with
`sha256sum`). The original manager `FUN_004117c0` (RVA `0x117c0`) loops projectile
slots at VA `0x4117e3..0x4119ec`. For each slot it calls the edge handler at
`0x4118a2`, the ground handler at `0x4118c5` when still live, and the participant
contact predicate at `0x4118f8`; an accepted vehicle-impact emitter is called at
`0x4119aa`. These calls occur before advancing to the next slot. The original calls
`FUN_004125c0` (RVA `0x125c0`) only after that loop, at `0x411b22`.

The sweep decrements a signed 16-bit countdown at `0x4125dd`; on a negative result,
weapon ID 6 causes a terrain-emitter call at `0x4125e8..0x4125f1`. When a removed
slot is not the last, `0x412616..0x41262b` copies the last record into it and the
loop rechecks the same slot (`0x412631..0x412647`). **Inferred from the instructions:**
if original slots 0, 1 and 2 all contain expired ID-6 shots at sweep entry, their sweep
requests occur for original records 0, 2, 1, not 0, 1, 2. This example has not been
captured from a running Original.

**Native limitation:** `FunFrontProjectileWorld` currently publishes `hits()` and
`expired()` as separate lists; `emit_terrain_expiry_cues` iterates the latter in the
pre-compaction slot order. The live loop sends the whole hit batch before the terrain
batch (the round-26 single-hit fix). Therefore it cannot represent an earlier slot's
ground request before a later slot's vehicle impact, and its weapon-6 sweep order can
differ after simultaneous removal. Neither case has an Original runtime comparison.
Do not infer a multi-shot match from the single EMP observation. A faithful follow-up
needs per-slot impact sequencing and the actual swap-and-recheck sweep order, plus
regression coverage and a controlled multi-projectile original trace.

## Round 28: native ordered projectile cue stream

The static ordering from round 27 is now represented by `FunFrontProjectileWorld` as a
per-update cue request stream. Ground and edge requests are recorded per slot before that
slot's accepted vehicle impact; weapon-6 sweep requests are appended during actual native
swap-and-recheck removal, using the projectile that occupies each removed slot. The live
owner and hosted paths route this stream through `emit_ordered_projectile_cues`. The viewer
no longer separately converts projectile-hit callbacks to sounds, avoiding duplicates;
the hit callbacks themselves remain available for non-audio consumers. Cue batches can
hold 1,500 requests, the maximum three requests per shot for the 500-slot pool.

**Native tests:** `fun-projectile-expiry` fires three differently positioned EMP shots
across a synthetic bound on the same tick and verifies sweep order 0, 2, 1; another
synthetic case verifies three vehicle impacts precede the three sweep requests.
`combat-cues` checks mixed ground/vehicle/sweep ordering, blocked hits and key routing.
These are native regressions against the static instruction interpretation, not an
original multi-shot trace. The existing round-26 original EMP hit replay still matches
health over 202 rows and projectile fields within 4.8e-9 (`mcr13-r28-emp-control`,
ignored local copy). The dev viewer target builds. Audio enqueue interleaving with RNG,
audible playback, and the multi-shot original runtime comparison remain unverified;
the `CombatScenario` optional cue sink retains its terrain-only contract and uses the same ordered request stream.

Validation of the round-28 tree: focused core cue, expiry, EMP and Quantumtorpedo asset
tests passed; focused dev cue and expiry tests and the dev viewer build passed. A one-track
Capture-mode frontend smoke with the Plasma fixture passed on the rebuilt executable under
isolated Xvfb. The smoke checks input and frames, not cue order or audible playback. An
initial smoke invocation with Deathmatch was rejected by the fixture's mode validation and
did not launch a session. `check_docs.py`, the preservation-audit check and `git diff
--check` passed. Ninja reported its existing recoverable premature-end-of-file warning.

## Round 29: original six-projectile impact cue sequence

`mcr13-r29-swarmer-audio-a` uses the isolated gated two-driver route, with a prepared
model-0 Swarmer (ID 5), P0 at (5.482646, -2.439214), a parked model-0 P1, and the
read-only audio and contact probes. The manifest records canonical EXE SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`, verified hooks,
race entry, runner exit 0 and profile restoration. This is prepared gameplay; no AI or
natural purchasing is claimed.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r29-swarmer-audio-a \
  --buy none --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --pose-tick 499 --p0-key 500:506:0x40 --shim FUN_PREPARE_POSE_WEAPON=5 \
  --audio-trace --contact-probe --end-tick 700 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r29-pair \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r29-swarmer-audio-a --native-bin /tmp/mcr-r29-pair \
  --model0 0 --model1 0 --weapon 5 --rounds 1 --fire-tick 504 --hold-until 505 \
  --end-tick 700 --world 41 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py \
  analysis/raw/qa-harness/mcr13-r29-swarmer-audio-a --key 381 --call 0x4126d4
```

**Observed:** on tick 538 the original enqueues six key-381 impact requests from
`FUN_00412650` (RVA `0x12650`, call VA `0x4126d4`), followed by a key-364 destruction
request. The six impact XY positions differ, making their order observable; P1 health
changes from 60 to -60. The earlier fire enqueue is key 379 at tick 504. These are sound
requests, not audible-playback observations.

**Differential:** the native combat replay produces six key-381 impact events at tick 538
in the same positional order; the largest absolute XY difference is 2.38e-7 at tolerance
2e-5. Both health values match over 202 compared rows and projectile fields match within
2.43e-7. The comparator selects key 381 and call `0x4126d4`; it does not compare the
subsequent destruction cue or audio volume. `fun_pair_replay` exposes optional `q` rows
via `FUN_PAIR_PRINT_CUES`; `fun_audio_compare.py` rejects empty, reordered, non-finite or
out-of-tolerance sequences. An asset-gated regression embeds the six original positions
and checks their order, key, tick and resulting P1 health through `CombatScenario`.

**Limits:** this directly covers six vehicle impacts in one update. It does not cover a
mix of ground and vehicle impacts or multiple EMP sweep requests, so those orderings
remain static-derived and native-tested only. It does not verify audible sound, volume,
RNG interleaving, natural equipment acquisition or the viewer's playback callback.

## Round 30: prepared simultaneous EMP removal sweep

`mcr13-r30-emp-sweep-a` starts with the same prepared model-0 EMP shot and world-41
pose as round 26. At tick 510 the opt-in `FUN_PREPARE_EMP_SWEEP_TICK` shim probe checks
that exactly one ID-6 projectile is live, copies its 48-byte record into slots 1 and 2,
shifts their Y coordinates by +0.2 and -0.2 float units, sets their copied sound handles
to -1, sets all three countdown words to zero, and sets the manager count to three.
The original projectile update, collision checks and `FUN_004125c0` removal handler run
unchanged. This is a **prepared pool state**, not natural simultaneous firing. The shim
logs its write; its built DLL SHA-256 is
`36771b475e954449e20a506bd0e231b1adc16b2bf466498b83155eab6c5d07cf`. The manifest
records canonical EXE and DAT hashes, verified hooks, race entry, runner exit 0 and
restored profile.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r30-emp-sweep-a \
  --buy none --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --pose-tick 499 --p0-key 500:506:0x40 --shim FUN_PREPARE_POSE_WEAPON=6 \
  --shim FUN_PREPARE_EMP_SWEEP_TICK=510 --audio-trace --end-tick 600 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r30-pair \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 FUN_PAIR_EMP_SWEEP_AT=510 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r30-emp-sweep-a --native-bin /tmp/mcr-r30-pair \
  --model0 0 --model1 0 --weapon 6 --rounds 1 --fire-tick 504 --hold-until 505 \
  --end-tick 600 --world 41 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py \
  analysis/raw/qa-harness/mcr13-r30-emp-sweep-a --key 397 --call 0x412960
```

**Observed:** at tick 510 the original enqueues key 397 three times at XY approximately
(5.31565428, -2.43921399), (5.31565428, -2.63921404), and (5.31565428, -2.23921394).
These identify original records 0, 2, 1, confirming the swap-and-recheck order for this
prepared case. Neither car loses health in the captured window.

**Differential:** `FUN_PAIR_EMP_SWEEP_AT=510` applies equivalent QA-only native state
preparation. All three key, tick and position records match in order within 3.5e-9
(tolerance 2e-5). Health matches on 102 rows per participant, and the surviving projectile
trace matches within 4.7e-9 before removal. `fun-projectile-expiry` checks probe preconditions
and synthetic compaction, while `fun-emp-missile-pair-local-asset` embeds the three original
cue positions and checks key, tick and order through `CombatScenario`. The pool preparation
is explicitly opt-in and does not occur in normal gameplay. This does not establish natural
simultaneous firing, mixed terrain/vehicle impacts, audio volume, audible playback or RNG
interleaving.

## Round 31: prepared mixed ground and vehicle impacts

`mcr13-r31-mixed-impact-a` starts from one original-constructed EMP projectile. At tick
510, the opt-in `FUN_PREPARE_MIXED_IMPACT_TICK` shim probe checks that the pool contains
exactly one live EMP record. It copies that 48-byte record to slot 1, clears the copied
sound handle and moves its X to 4.9. It changes slot 0's weapon byte to Plasma ID 2 and
its Z to -0.1, then sets the active count to two. It does not replace or bypass the
original projectile, terrain, contact, audio or removal handlers. These are **prepared
projectile records**, not naturally constructed Plasma or a natural firing sequence.
The shim SHA-256 is `2cd2d095e651fc456b86776147d505b22de9b3cce4cde74c451fdd2923824cfa`;
the manifest records the canonical EXE and DAT hashes, verified hooks, race entry,
runner exit 0 and restored profile. The shim log confirms preparation.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r31-mixed-impact-a \
  --buy none --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --pose-tick 499 --p0-key 500:506:0x40 --shim FUN_PREPARE_POSE_WEAPON=6 \
  --shim FUN_PREPARE_MIXED_IMPACT_TICK=510 --audio-trace --contact-probe --end-tick 600 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r31-pair \
  analysis/qa_harness/fun_pair_replay.cpp build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 FUN_PAIR_MIXED_IMPACT_AT=510 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r31-mixed-impact-a --native-bin /tmp/mcr-r31-pair \
  --model0 0 --model1 0 --weapon 6 --rounds 1 --fire-tick 504 --hold-until 505 \
  --end-tick 600 --world 41 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r31-mixed-impact-a \
  --event 0x412960:397 --event 0x4126d4:396
```

**Observed:** at tick 510 the original enqueues key 397 at the Plasma ground location,
then key 396 at the EMP vehicle impact, then key 397 at the EMP sweep location. The
latter two share XY (4.88680553, -2.43921399); the first is at (5.31634903, -2.43921399).
P1 health changes 60 to 50 and its EMP counter starts at 360. These are audio enqueue
requests; no audible playback is claimed.

**Differential:** the opt-in native `FUN_PAIR_MIXED_IMPACT_AT=510` prepares the equivalent
native pool state. Its ordered cue stream matches the three keys, ticks and positions in
sequence within 4.4e-9 (tolerance 2e-5). Health matches for 102 rows per participant;
projectile fields before removal match within 4.7e-9. `fun_audio_compare.py` now accepts
multiple selected call/key pairs and rejects a reordered sequence. The asset-free expiry
test covers probe preconditions and the native ground/vehicle/sweep stream; the asset-gated
EMP test embeds the original key and position sequence and P1 health. These are bounded
prepared cases, not proof of all mixed impacts, natural acquisition, audible volume,
RNG interleaving, or the live viewer's callback order.

## Round 41: EMP missile shield cue

A purchased EMP missile hitting purchased Active Armor requests keys 396, 416 and 397 in that order at tick 529. Native replay previously omitted key 416; its ordered projectile stream now requests the shield cue between impact and EMP sweep, matching the observed positions within `2.10e-9`. The terrain-only route excludes this vehicle cue. This verifies enqueue requests for one prepared-pose encounter, not audible mixing or every simultaneous-impact case. Capture details, commands and trace hashes are in [round 41](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-41-purchased-active-armor-against-a-purchased-emp-missile).

## Round 42: ordinary missile shield cue on a hosted target

The canonical executable SHA-256 is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. In `FUN_0040ef00` (RVA `0xef00`), the protected-damage branch requests positional key 416 at `0x40ef4c` and consumes the protection byte at `0x40ef51`.

In isolated run `mcr13-r42-purchased-armor-missile-a`, P0 (model 0) bought a Missile and P1 (model 2) bought Active Armor. P0's pose was prepared at tick 499; P1 armor and the shot were not prepared. The trace confirms equipped front ID 3 at tick 504 and P1 armor installed with protection 1 at tick 480. These snapshots corroborate the recorded garage route, but do not alone establish it. The runner verified hooks and race entry, exited successfully and restored the profile.

**Observed:** P1 health remains 80, protection changes 1 to 0 at tick 530, and `0x40ef4c` requests key 416 at XY (4.852646350860596, -2.4999499320983887). The trace contains no selected projectile impact request for that blocked hit.

**Native comparison:** health, protection, EMP, positions and planar velocities match across 152 sampled rows; maximum projectile-position difference is `4.66e-9`. The projectile cue stream now emits the shield request for blocked hits on any participant instead of relying on a victim-state signal read only for the local car. Its key, tick and position match the original within `2.10e-9` (tolerance `2e-5`). The native regression checks both participant directions and absence of a duplicate victim-state signal; an asset-gated fixture checks this captured event. Audible mixing, other shield sources and simultaneous impacts remain unverified.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r42-purchased-armor-missile-a \
  --buy weapon:3 --model 0 --buy1 special:2 --model1 2 --world 41 \
  --pose-um 5482646,-2439214,0,3141593,-1000000,0 --p0-key 500:506:0x40 \
  --special-trace --audio-trace --end-tick 650 --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r42-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r42-purchased-armor-missile-a --native-bin /tmp/mcr-r42-pair \
  --model0 0 --model1 2 --weapon 3 --rounds 1 --fire-tick 504 --hold-until 506 --end-tick 650 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r42-purchased-armor-missile-a \
  --event 0x40ef4c:416
```

Ignored trace SHA-256: `fun_duel_special.bin` `e4c4075cd645d6b5cd41e4565b8c48ecc2fda285f87570d6e5c13a24d105deff`, `audio_events.txt` `dd91b94bd535c9c1557a8355393cfa2bbb294cf62d48243bfff8d762dd089148`, `pair_compare.json` `feeeaa35a1c6cfcddc2e51cc450db04fe24082d83f6bfa9ee5371aa46b7f0d63`, `audio_compare.json` `99b59a091a042dd5c973f243365015b9d1b27d1276897a3efeebd33f91cc7f81`.

## Round 43: rear and collision shield request routing

The round-39 and round-40 original traces record key 416 at tick 600 for a standard mine and an EMP mine, respectively, against prepared P1 protection. Their observed positions are both (4.852646350860596, -1.3025826215744019). The original calls are `0x40ef4c` for ordinary damage and `0x40e651` for the EMP effect. Capture commands, state comparisons and trace hashes appear in [round 39](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-39-prepared-active-armor-against-a-purchased-standard-mine) and [round 40](MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-40-prepared-active-armor-against-a-purchased-emp-mine).

Previously, the native rear pass stored this signal on the victim while the viewer only read the local car. The rear update now carries each shield position to the live rear-cue callback; the victim state is not also marked, avoiding a duplicate for the local car. The asset-gated pair test runs the production rear pass and cue emitter for both recorded encounters, requiring exactly one key-416 request at tick 600 within `2e-6` of each original position. These are prepared-protection encounters; audible playback and interleaved multiple-contact ordering are not verified.

The collision pass now likewise reports shield requests for any victim and routes them through the live combat-cue callback, before that pair's spark request. This ordering is a static inference: in pinned executable `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, `FUN_0040d9b0` (RVA `0xd9b0`) calls damage `FUN_0040ef00` at `0x40e3ca` before its key-368 request at `0x40e43e`; the protected-damage branch requests key 416 at `0x40ef4c`. Native tests cover each participant as the protected collision victim and reject a duplicate victim-state cue. A later prepared-protection collision captures the shield and spark sequence ([round 44](#round-44-protected-collision-with-a-purchased-ram-booster)); broader interleaving remains unverified.

## Round 44: protected collision with a purchased Ram-Booster

The isolated `mcr13-r44-armored-ram-a` run used the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. P0 bought a Ram-Booster; its pose and P1 protection were prepared at tick 499. P0 drove into parked P1. The runner verified hooks and race entry, exited successfully, and restored the profile. The original collision path and damage handler remained active.

**Observed:** at tick 598 P1's protection changed 1 to 0 while health remained 60; P0 health changed 100 to 99. The original requested shield key 416 from `0x40ef4c`, followed by collision key 368 from `0x40e43e`, both at (4.852646350860596, -2.430558919906616). At tick 654 P1 health changed 60 to 52 and another key-368 request occurred. This is one prepared-protection, prepared-pose collision, not a purchased P1 armor capture.

**Native comparison:** health and protection match all 202 sampled rows; maximum position or planar-velocity difference is `2.99e-8`. All three selected cue requests match in tick, order and position within `8.61e-10`, at tolerance `2e-5`. The asset-gated `fun-rear-pair-local-asset` test checks the two contacts, consumed protection and tick-598 shield/spark sequence. The replay's `FUN_PAIR_PRINT_WORLD_CUES=1` enables cue logging only for this QA comparison. Other collision angles, participants, simultaneous contacts, and audible mixing remain unverified.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r44-armored-ram-a \
  --buy special:1 --model 4 --world 41 --pose-um 4852646,-3500000,0,1570796,0,1000000 \
  --p0-key 500:640:0x01 --special-trace --audio-trace --shim FUN_COLLISION_TRACE=1 \
  --shim FUN_PREPARE_ACTIVE_ARMOR=1 --end-tick 700 --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r44-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_WORLD_CUES=1 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r44-armored-ram-a --native-bin /tmp/mcr-r44-pair \
  --model0 4 --model1 0 --weapon -1 --rounds 0 --fire-tick 504 --hold-until 504 \
  --end-tick 700 --collision --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r44-armored-ram-a \
  --event 0x40ef4c:416 --event 0x40e43e:368
```

Ignored trace SHA-256: `fun_collision_calls.bin` `d06d016d389a9eb1f9927b2556d006e7ae44a5b263b1e04fb728cba1575ae096`, `fun_duel_special.bin` `e7a22793d704c0bc587559af9a2c34d7687883d13fe158e3c206365e15ef64db`, `audio_events.txt` `47773b5b3056398971528973775c10aed5103f75bf1ffd9175556a8a30275a5e`, `pair_compare.json` `2f4e6cebb9e2881096e67d0be56bb29376eb19a12354c4633f55fe639af02bf6`, `audio_compare.json` `2d3577316528c1779d211ed7f9e4089976c530546fe0049730e562097b1e7139`.

## Round 47: machine-gun impact variants and shared draws

The isolated `mcr13-r47-machinegun-audio-a` run used pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. P0 bought the standard machine gun and held fire against a parked P1; P0's pose was prepared at tick 499. Hooks and race entry were verified, the runner exited 0, and the profile was restored. The original projectile and sound handlers remained active.

**Observed:** the original enqueued impact keys 384, 385, 385, 385, 387 and 385 at ticks 510, 534, 558, 582, 606 and 630. The audio probe records the shared RNG state immediately before the first impact as `0xd2f65b55` and after the sixth as `0xa8d2826b`; these six states are consecutive applications of `FUN_0044fcb0` (RVA `0x4fcb0`). At `0x412691` the vehicle-impact handler draws even for a single-entry row; terrain draws at `0x412915`. The index is the pinned multiply/shift sequence, including the maximum-draw next-cell case.

**Native change and comparison:** projectile cue handling now consumes one caller-owned cosmetic RNG draw for each eligible vehicle or terrain request, even when no audio callback is installed, and resolves the table key in request order. The viewer preloads machine-gun keys 384–394. Seeded with the recorded state before the first impact, the native pair replay matches these six keys, ticks and XY positions within `4.51e-9` at tolerance `2e-5`; the asset-free cue test also checks the six keys and final RNG state. The original's later impacts include intervening RNG draws from other systems, which the native shared stream does not yet fully reproduce. Thus this does not establish the unseeded live sequence, all RNG interleavings, terrain variants against an original runtime capture, or audible playback. At the maximum draw a single-entry row selects key 0; its request is represented but key 0 is not preloaded for playback.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r47-machinegun-audio-a \
  --buy weapon:2 --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --p0-key 500:800:0x40 --audio-trace --end-tick 900 --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r47-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 FUN_PAIR_PROJECTILE_RNG=0xd2f65b55 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r47-machinegun-audio-a --native-bin /tmp/mcr-r47-pair \
  --model0 0 --model1 0 --weapon 0 --rounds 10 --fire-tick 504 --hold-until 800 --end-tick 630 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r47-machinegun-audio-a \
  --event 0x4126d4:384 --event 0x4126d4:385 --event 0x4126d4:386 --event 0x4126d4:387 --through-tick 630
```

Ignored trace SHA-256: `audio_events.txt` `cc7ee755dff24984c3509eb5b712474ace84580a2001fa2266f0c95e94508fb6`, `fun_duel_pose.bin` `b53326f2d5fdb51bb3ea925aea27a4938c658aa2a2e3c3bd191113559d6231c1`, `pair_compare.json` `205de2c1bd90b0ea7b059c829c9ef5acd5a329c863c91402adacd371b4110e2c`, and `audio_compare_first_six.json` `d69af7ce2784acc7c9f8ca635a683f2be2b9764af7bea4155debb7e3985ece51`.

## Round 48: machine-gun boundary impact variant

In isolated `mcr13-r48-machinegun-edge-a`, the pinned executable (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`) ran with P0's pose and one machine-gun round prepared at tick 499; P1 remained parked away from the path. Hooks and race entry were verified, the runner exited 0, and the profile was restored. The original projectile and terrain handlers ran unchanged.

**Observed:** the shot was live from ticks 504 through 514. At tick 515 the `FUN_00412ad0` edge call (RVA `0x12ad0`) changed its lifetime from 32756 to -1 at approximately `(-5.055858135, 5.156594276, 0.04)`. The terrain emitter `FUN_004128f0` (RVA `0x128f0`) requested key 388 at `0x412960`. The audio log recorded RNG state `0xd2f65b55` before the impact and `0x098520c4` after its draw.

**Differential:** with that pre-impact RNG state supplied, native pair replay matched the edge expiry, key 388 and tick 515; cue XY differs by at most `4.78e-9`, and sampled projectile fields by at most `4.88e-9` at tolerance `2e-5`. The asset-gated `fun-projectile-original-trace-local-asset` regression checks that the shot is alive at 514, removed at 515, and emits the captured key, position and post-draw state. This is a single prepared-shot edge case; other machine-gun variants, ground contacts, full shared-RNG interleaving, and audible playback remain unverified.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r48-machinegun-edge-a \
  --buy none --model 0 --world 41 --pose-um=-4158753,5352000,0,3356126,-977076,-212891 \
  --pose-tick 499 --p0-key 500:506:0x40 --shim FUN_PREPARE_POSE_WEAPON=0 \
  --d27-probe --audio-trace --end-tick 650 --timeout 420 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r48-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 FUN_PAIR_PROJECTILE_RNG=0xd2f65b55 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r48-machinegun-edge-a --native-bin /tmp/mcr-r48-pair \
  --model0 0 --model1 0 --weapon 0 --rounds 1 --fire-tick 504 --hold-until 506 --end-tick 650 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r48-machinegun-edge-a \
  --event 0x412960:388 --event 0x412960:389 --event 0x412960:390 --event 0x412960:391 \
  --event 0x412960:392 --event 0x412960:393 --event 0x412960:394
```

Ignored trace SHA-256: `audio_events.txt` `b130b6b96de3338f0b1ed398fc34e1c5277e7d72cc5899bff0553d31ec4bc1c9`, `fun_proj_state.bin` `3c0f2f1824fddab3b0e661e42dadcc46fc45bae97e223e75792dc0a6eb1e1e11`, `fun_proj_edge_calls.bin` `a141107d20b62803dc21cc8d2a37ecf688e94d136c28c944a36592b31120dfc7`, `pair_compare.json` `53340eba8da73e3bec665e459b0a48994f8e0869c0fa736379cb567d34bcf466`, and `audio_compare.json` `ccde79351c81a54a04d0f8a33e10c11f3f6ef6f46812c2674668deb5ee29bee7`.

## Round 49: separate projectile and pickup RNG states

The round-47 implementation initially routed projectile sound draws through `FunGameplayRng`. That was incorrect: pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` uses `FUN_0044fcb0` (RVA `0x4fcb0`, global `0x470c4c`) for impact sounds, while pickup placement uses `FUN_0044ec20` (RVA `0x4ec20`, global `0x46f1ec`). Both use the same recurrence but have separate state. The native live path now keeps a distinct process-lifetime, zero-initialized cosmetic state and leaves `FunGameplayRng` for pickups and flags. A regression verifies that a projectile cue advances only the cosmetic state. Other original cosmetic consumers, including skid and low-health effects, are not yet connected to this stream.

The round-47 audio trace shows 13 state advances between each impact from ticks 630 to 726: one impact draw and 12 intervening draws per 24-tick interval. A plausible source is the low-health presentation branch: `FUN_0040b460` sets `ebx=2` at `0x40b468`, calls the cosmetic RNG in a two-iteration loop at `0x40b770..0x40b7af`, and reloads its countdown to 3 at 120 Hz (`0x40b6c6..0x40b6e9`). P1 health crosses below 30 on the sixth hit at tick 630. This was an inference in round 49; the later [round-50 call-site trace](#round-50-low-health-cosmetic-rng-call-trace) confirms the low-health draws and their ticks for this encounter. Other effects and interleavings remain unverified.

## Round 50: low-health cosmetic RNG call trace

In `mcr13-r50-low-health-rng-a`, P0 bought a machine gun and fired at parked P1 using the round-47 prepared shooter pose. The opt-in shim trace call-through verified the pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and the original call targets, retained the original generator and handlers, and recorded call site, tick, state before/after and returned value. The runner reported verified hooks, race entry, exit 0 and profile restoration. P1 health crossed below 30 at tick 630.

**Observed:** at `0x40b770` the low-health routine drew twice at ticks 631, 635, 639, 643, 647 and 651; those twelve draws bridge the post-impact RNG state `0xa8d2826b` at tick 630 to pre-impact state `0xd1f05dc7` at tick 654. The next impact call at `0x412691` produced `0x7c93616e`. The bounded trace contains 100 calls: ten vehicle-impact draws and 90 low-health draws, with each individual transition validated by `fun_cosmetic_rng_trace.py`. Static initialization clears the countdown at `0x407efb`; the original loop count is two (`0x40b468`, `0x40b770..0x40b7af`) and its 120-Hz reload is 3 (`0x40b6c6..0x40b6e9`).

**Native:** `FunLowHealthLatch` now models that countdown and two cosmetic draws for active latched cars. The live loop applies it to the local car and controlled or hosted participants; `CombatScenario` can use a caller-owned cosmetic stream for a deterministic comparison. Seeded with the original state before the first impact, native replay matches all ten original impact keys and ticks through 726, with XY error at most `4.51e-9`; P1 health matches all 302 sampled rows, and projectile fields are within `4.76e-9`. Asset-free countdown and asset-backed sustained-fire tests cover the captured sequence. At round 50 the low-health particle ring/rendering was not implemented; a bounded later rendering is recorded in [round 123](MCR-13-LASER-PRESENTATION.md#in-game-plume-rendering-round-123). Other RNG callers, multi-car interleaving, resets, audible playback and unseeded process-wide parity remain open.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r50-low-health-rng-a \
  --buy weapon:2 --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --p0-key 500:800:0x40 --audio-trace --shim FUN_COSMETIC_RNG_TRACE=1 --end-tick 800 --timeout 420 --iso /mnt/asphalt
python3 analysis/qa_harness/fun_cosmetic_rng_trace.py \
  analysis/raw/qa-harness/mcr13-r50-low-health-rng-a/qa-io/fun_cosmetic_rng_calls.bin
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r50-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_PRINT_CUES=1 FUN_PAIR_PROJECTILE_RNG=0xd2f65b55 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r50-low-health-rng-a --native-bin /tmp/mcr-r50-pair \
  --model0 0 --model1 0 --weapon 0 --rounds 10 --fire-tick 504 --hold-until 800 --end-tick 800 --pose-at
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r50-low-health-rng-a \
  --event 0x4126d4:384 --event 0x4126d4:385 --event 0x4126d4:386 --event 0x4126d4:387
```

Ignored trace SHA-256: `fun_cosmetic_rng_calls.bin` `515d9a3fe1327edef6f597cc5abacd4f65f985bb1772f43bf0e4cb5541253280`, `audio_events.txt` `cc7ee755dff24984c3509eb5b712474ace84580a2001fa2266f0c95e94508fb6`, `pair_compare.json` `9d5bef4952ed203c43ff98dda52e3738d123855948858d028840cfc81c39ff0d`, `audio_compare.json` `b36aa3c3156d993335cb4b0b035800643d264242d962e5701a1ddffa1011e622`. Shim SHA-256: `ed2002e1d4cd90a731ac3cb539b6743859d250aa82c0cebedb7e98cab9a89e18`.

## Hosted firing cues (native integration)

The controlled hosted participants now emit front-fire cues using the same
per-slot ammunition comparison as the local participant, measured immediately
around their projectile update. Each cue records the hosted participant ID.
The local comparison likewise occurs before the pickup pass, so a pickup later
in that update does not hide the preceding shot. This is a native integration
change based on the existing fire-key table and capture evidence above; hosted
cue ordering and audible playback have not been compared with the original.
`fun-participant-combat` checks cue generation for held and released hosted fire.

## Round 68: same-tick oil and machine-gun impact RNG ordering

The isolated `mcr13-r68-oil-impact-order-a` run uses executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`. P0 purchased a standard machine gun; the shim prepared its pose and two oil charges, while P1 remained parked. Controlled keys hold front fire and request oil on the two predicted impact ticks. The original weapon, object and damage handlers ran. Hooks and race entry were verified, the runner exited 0, and the profile was restored. Oil equipment is prepared, not garage-purchased.

**Observed:** the original cosmetic trace contains the allocator draw at `0x40f839` immediately before the vehicle-impact draw at `0x412691` on each of ticks 510 and 534. The four consecutive states/draws are `0xd2f65b55 -> 0x098520c4` (2437, oil frame 0), `0x098520c4 -> 0xa2974c77` (8855, impact key 385), `0xa2974c77 -> 0x2e15555e` (11797, oil frame 3), and `0x2e15555e -> 0x20ad96a9` (8365, impact key 385). The original coordinator calls object creation at `0x42046e` before the projectile manager at `0x4204e1`; the trace confirms that order in this case. P1 later enters the low-health sequence, adding two recorded cosmetic draws every four ticks from 631.

**Native comparison:** a seeded `CombatScenario` replay matches both players' recorded health and planar motion on 228 ticks (499–726), projectile fields within `4.76e-9`, and ten ordered impact cue keys/ticks with positions within `4.51e-9` at tolerance `2e-5`. The original rear trace ends at tick 640: 142 rear-object rows (499–640) match the native object sets and positions within `1.54e-9`; frames match at all 131 rows from 510 through 640. The pair comparison explicitly reports the 86 missing original rear rows at 641–726, which are not evidence of either a match or mismatch. `fun-rear-impact-order-compare.py` checks the two original call-site pairs and all recorded oil-frame rows; `combat-cues` pins the two oil/impact draws and final state. Other participant orderings, natural equipment purchases, unknown cosmetic consumers, and the frame-10 rendering edge case remain open.

The pair comparator formerly treated a missing original rear trace row as an observed empty pool, creating a false mismatch after tick 640. It now compares only present original rows, reports coverage and the first missing tick, and rejects empty, truncated or duplicate original rear traces. Native player-row coverage is separately required for the requested window. `test_fun_pair_compare.py` checks missing rows versus truly observed empty rows.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r68-oil-impact-order-a \
  --buy weapon:2 --model 0 --world 41 --pose-um 5482646,-2439214,0,3141593,-1000000,0 \
  --p0-key 500:506:0x40 --p0-key 506:512:0xc0 --p0-key 512:530:0x40 \
  --p0-key 530:536:0xc0 --p0-key 536:800:0x40 --rear-trace \
  --shim FUN_PREPARE_REAR=2 --shim FUN_COSMETIC_RNG_TRACE=1 --audio-trace --end-tick 800 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --timeout 480 --iso /mnt/asphalt
c++ -std=c++20 -O1 -Iinclude -o /tmp/mcr-r68-pair analysis/qa_harness/fun_pair_replay.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a
FUN_PAIR_REAR_CHARGES=2 FUN_PAIR_PRINT_CUES=1 FUN_PAIR_PRINT_REAR_FRAMES=1 \
  FUN_PAIR_PROJECTILE_RNG=0xd2f65b55 python3 analysis/qa_harness/fun_pair_compare.py \
  analysis/raw/qa-harness/mcr13-r68-oil-impact-order-a --native-bin /tmp/mcr-r68-pair \
  --model0 0 --model1 0 --weapon 0 --rounds 10 --rear-id 1 --fire-tick 504 \
  --hold-until 800 --end-tick 726 --pose-at
python3 analysis/qa_harness/fun_rear_impact_order_compare.py analysis/raw/qa-harness/mcr13-r68-oil-impact-order-a
python3 analysis/qa_harness/fun_audio_compare.py analysis/raw/qa-harness/mcr13-r68-oil-impact-order-a \
  --event 0x4126d4:384 --event 0x4126d4:385 --event 0x4126d4:386 --event 0x4126d4:387 --through-tick 726
```

Ignored SHA-256: cosmetic RNG trace `c0c15d7ead52481cb8fc10696e7d15cb9895a61131e033ea2db2c856243423fd`; rear-object trace `6167009cac4666416eacbbd26cbb6fdff57ee7961ea008558fd427032ef9d1f9`; audio trace `db28ba9a73361a93b94adc405a473bad6132af60c5e5bcdf793a710e36ca35c0`; pair comparison `6befb222e2a5ee98f47cf2e47a513d734367982278f4faa9dadd22a9b4a9c0e4`; native replay `726a45496cae5646e99128d389213c0cdf562877bd7234bb23d6fe67c42518a0`; shim `4a41995288f9295c928a374ac54e24e855a9e5bbbd245e33de757cac2359107b`.
