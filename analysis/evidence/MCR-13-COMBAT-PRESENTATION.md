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
  key from a table or register: `0x40b43a` (FUN_0040aef0, table 372-378), `0x40f8f0`
  (placement), `0x40fedc`, `0x40ff7f`, `0x4100f5` (FUN_0040fcd0), `0x4101ef`
  (FUN_004101c0), `0x4117ab` (fire table), `0x4126d4` and `0x412960` (impacts,
  FUN_00412650 and FUN_004128f0), and `0x420d66` (FUN_004201b0, role not established).
- **Fire sounds are table-driven.** `FUN_00411390` writes a stack table of keys
  and reads it with `mov 0x38(%esp,%eax,4)` (`0x4117a3..0x4117ab`). The table
  base is body offset `+0x34`, so entry `W` is at `+0x34+4W`. Stores are at
  `0x4113cf..0x4113f7` (`0x41139a`, `0x41139e`, `0x4113a2` and `0x4113a6` also
  store 379 in the working slots before entries 0-4 are overwritten).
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
| ID 0 Standard machinegun | 383 (`FUN_00411390` table[0]) | runtime table | fire static table, index inferred, not wired |
| ID 1 Homing missile | 379 (table[1]) | runtime table | fire static table, index inferred, not wired |
| ID 2 Plasma | 395 (table[2]) | runtime table | fire static table, index inferred, not wired |
| ID 3 Missile | 379 (table[3]) | runtime table | fire static table, index inferred, not wired |
| ID 4 Laser | **398** (table[4]) | 399 observed twice (`0x4126d4`, runtime table) | fire **logged** at `0x4117ab` (ticks 558, 576): wired |
| ID 5 Swarmer | none (no store to table[5]) | runtime table | unresolved |
| ID 6 EMP-missile | none (no store to table[6]) | EMP contact (unresolved) | unresolved |
| ID 7 Quantum torpedo | 401 (table[7]) | runtime table | fire static table, index inferred, not wired |
| ID 8 Disruptor | 405 (table[8]) | runtime table | fire static table, index inferred, not wired |
| ID 9 Cluster fragment | none (spawned by cluster expiry, not by the trigger) | 409 observed on accepted hits | wired (`rear_explode`) |
| Mine (definition 0) | 408 placement (`+0x14`) | 409 contact (`+0x18`, `0x40f0b3`) | static, logged; wired |
| Oil (definition 1) | 410 (`0x40f0ec`) | 411 (`0x40f0f7`) | static, logged; wired |
| Glue (definition 2) | 412 (`0x40f12c`) | 413 (`mov %ebp`, `0x40f137`) | static, logged; wired |
| EMP mine (row 3, inferred) | placement key is register-held (`0x40f16c`) | contact key register-held (`0x40f173`) | unresolved; the EMP loop 415 is wired (see below) |
| Cluster mine (row 4, inferred) | placement key unresolved | 409 (`0x40f1b3`) | contact static; wired via `rear_explode` |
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

- `0x40aef0` table `372..378` (`0x40b3db..0x40b427`, read at `0x40b42f` from word
  `+0xb58`): the index source and event are not established. Not wired.
- Fire rows 0, 1, 2, 3, 7, 8: the index-to-weapon mapping is inferred from the single
  logged Laser value (table[4] = 398). Not wired until one more request is logged.
- Impact keys: `FUN_00412650` reads `esi+0x60e0+4*edx+16*slot` (inferred) at `0x4126d4`;
  no static fill was found. Laser beam 399 and ID-9 hits 409 come from logs only.
- `FUN_0040c9f0`: `push $0x16a` (`0x40cc9d`, key 362) and a shared call at `0x40cd58`
  reached with key 363 (finish, `0x40cd1a`) or 419 (`0x40cd4d`). Role of 362 and of the
  419 branch not established.
- Row base `0x124` contact key 418 (`0x40f1f7`) and row base `0x1e4` contact key 421
  (`0x40f404`): roles not established.
- EMP contact key (row 3, `0x40f16c..0x40f173`): register stores; not established.
- Key 417 (`FUN_0040c150`, `0x40c25d`, labelled "extra" in the function map): role not established.

## Cross-check with the catalog

The catalog lists 425 resources, including every key 360-424 used here. The
offset and length of each key are read from `datfile-catalog.json`. Keys 362 and 422 share a length
(41692) but not contents, so no sharing is claimed. Key 366 is `RIFF/WAVE`; the rest are
raw PCM handled by `decode_original_pcm_u8`.

## Portable table and wiring

- Table: `include/mcr/audio/combat_cues.hpp`, `src/audio/combat_cues.cpp`. Keyed by
  cue identity; each row has a key, status and address evidence. `wired_sound_for`
  returns a key only for statuses `static_call_site`, `static_loop_record`,
  `static_definition` or `static_table_observed`. `SoundId::laser_fire = 398` was added.
- Event list and emitters: `include/mcr/simulation/combat_cues.hpp`,
  `src/simulation/combat_cues.cpp`. A bounded `CombatCueLog` (64 entries, overflow
  counted); emitters are read-only and a null log is the default-off consumer.
- Native consumers: `src/app/native_race_viewer.cpp` (`play_cues`, rear, refill and
  hit callbacks; key 398 added to the preload list), and
  `src/app/native_original_drive_loop.cpp` (front fire from the ammunition drop of each
  slot, destruction from the Fun death transition). Gameplay code and
  `FunFrontProjectileWorld` are unchanged.
- Behaviour: rear, refill and hit cues keep their keys, order and positions.
  New audible effects: Laser fire (398) and the Fun destruction cue (364).

## Verification

- `mcr_combat_cues_tests` (`combat-cues`): table coverage, fixed keys against the static
  evidence, fire policy, log bounds, null consumer, rear, hit, refill and fire
  ordering, and positions. Deterministic; no assets.
- `dev` preset build and `ctest --preset dev`: 93 tests, all passed (one local-asset
  test skipped because its asset is absent).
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
