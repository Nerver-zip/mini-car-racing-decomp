---
title: "MCR-13 open items, round 13: car-to-car separation, mass and spark volume, pickup kinds and respawn, sound keys 362/417/418/421, multi-car scope"
summary: "Static x86 decode of the car-to-car routine FUN_0040d9b0 (separating branch, victim-only nominal speed, spark handle and volume byte), the pickup rows and handlers (kinds 20 to 23, respawn counters shared with the pool), and the sound keys 362, 417, 418 and 421 with their gates. Native: restitution clamp at -1, spark volume byte on the cue event, asset-free tests. Scope: normal Fun play has no computer cars; other cars are human slots with their own bindings."
category: evidence
status: current
tags:
  - evidence
  - mcr-13
  - collision
  - pickups
  - audio
  - presentation
  - scope
---

# MCR-13 open items, round 13

## Scope and identity

- Pinned `AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
  (checked before the reads). Disassembly is `objdump -d -Mintel` on that file, kept in a scratch directory
  outside the repository. Addresses are VAs (image base `0x400000`); RVAs quoted from other notes add `0x400000`.
- No Wine, Xvfb, GUI or ctest run matching the excluded patterns. Every original-side fact is static.
- Labels: **static** = pinned x86 decoded here; **inferred** = reasoned from static facts; **unverified** = not established.

## 1. Car-to-car routine `FUN_0040d9b0`: separating branch, mass, spark

### 1.1 Restitution term and the separating branch (c > 0)

- `c = (rel . N_v) / |rel|` (`0x40e1ba..0x40e1e2`). The c used by the impulse is copied to `[esp+0x64]` (`0x40e1ec`).
- Restitution term `x` (`0x40e1e2..0x40e229`), constants `0.0` at `0x45c358` and **`-1.0` at `0x45c390`**:
  - `c > 0` (the victim moves away from the other car): `x = 0` (`0x40e1fb`).
  - `c <= 0` and `c >= -1`: `x = c`.
  - `c < -1` (`fcomp 0x45c390`, `test ah,1`, store at `0x40e21a`) or unordered (NaN): `x = -1`.
  - `e = 0.95 + 0.5 x` (`0x45c588`, `0x45c1c0`).
- **Static, separating branch.** There is no test between `0x40e1e2` and the velocity store `0x40e2a3` that skips the
  velocity update for `c > 0`. So a separating victim still gets `jn = -(a+b) e` with `e = 0.95`: its normal speed
  relative to the average is reflected (times 0.95), which turns it back toward the other car.
- **Static, impulse for c > 0.** `J = 1.2 (-w c |rel|) / (M_v/2)` is negative. The booster branch removes the `-0.3`
  offset (`0x40e35d`) but multiplies only after the clamp, so `J` is clamped to `0` (`0x40e363..0x40e37f`) in both cases
  and `amount = trunc(10*0 + 0.5) = 0` for each victim.
- **Static, zero-amount call still runs.** `FUN_0040ef00(0, cause)` is called for each victim (`0x40e3ca`). It stores
  `+0xb90 = 0`, `+0xa0c = cause`, `+0xb0c = 40` (`0x40ef5e..0x40ef99`), and sets the self-penalty latch only when the car is
  dead and the source is itself (`0x40efa2..0x40efb8`). The health is unchanged. The protection check does not fire (`0 <= 15`).
- **Static, no spark.** The spark is raised only when the maximum impulse is positive (`0x40e3fe..0x40e40d`); for c > 0 it is `0`.
- **Native, before this round.** `resolve_vehicle_collision` already took `x = 0` for `c > 0` and the same velocity path,
  so the separating branch was already decoded; the fact was not tested. **Native change:** `x = -1` for `c < -1` was missing
  (only NaN was handled). Now `original_restitution_term` (`include/mcr/simulation/vehicle_collision.hpp`) covers all branches.
  The change is at float rounding level (`|c| > 1` only through rounding), and the test below pins the boundary.

### 1.2 Mass: does `+0xaa8` enter, and for whom

- `+0xaa8` is read once in the routine: `fld DWORD PTR [ebx+0xaa8]` at `0x40e347`, then divided by `2.0` (`0x45c3a0`).
  `ebx` is the **victim** (`ebx = esi` for `k = 0`, `ebx = edi` for `k = 1`, `0x40e015`, `0x40e07d`; the damage cause
  `+0xaa4` is loaded from the other car, `0x40e00f`, `0x40e06f`).
- So the victim's own nominal speed divides only its impulse: `J = 1.2 K_v / (M_v/2) - 0.3`, with
  `K_v = -w_v c |rel|`. The source's `+0xaa8` is not read. The velocity update (`avg + dv`, `e`, `c`, `w`) has no mass term.
- **Inferred.** Momentum is not conserved: both victims get an equal-mass velocity update, and only damage depends on mass.
- Native: `VehicleCollisionBody::nominal_mass` is per body and used only for `victim.nominal_mass` (the same reading).
  Test `test_unequal_mass` (`tests/simulation/vehicle_collision_test.cpp`) checks the relation `J + 0.3 = K/(M/2)` for the second car
  (light 6, heavy 1), the first car unchanged by the second car's mass, a heavier first car taking 0, and velocities identical
  across the mass choices (`1e-12`).

### 1.3 Spark: `FUN_00443e10` and `FUN_00443fc0`

- **Sound request** (`0x40e40f..0x40e43e`): `FUN_00443e10(key 0x170 = 368, x, y)` with `x, y` the **first car's**
  position after the victim updates (`[esi+0x6f8]`, `[esi+0x700]`, read at `0x40e40f`, after the loop). `ecx` is the sound
  manager `[esi+0xa6c]`.
- `FUN_00443e10` enqueues into a queue of at most 100 records (count `[+0x3c]`, record stride 40 from `+0x40`), per the
  earlier round's decode. The record's volume byte is at record `+0x10`; the handle is returned to the caller.
- **Intensity** (`0x40e449..0x40e45f`, re-read): `ftol((0.9 * [esp+0x54] + 0.1) * 255.0)` with `0x45c498 = 0.9`,
  `0x45c3a8 = 0.1`, `0x45c494 = 255.0`, and `ftol` at `0x451f30`. `[esp+0x54]` is the maximum clamped impulse of the pair
  (its store is in the victim loop; not re-read here).
- **Volume store** (`FUN_00443fc0`, `0x443fc0..0x44400b`): finds the record with id = handle (`0x443fd4..0x443fea`), sets its
  flag `+8 |= 2`, and stores `dl`, the **low byte** of the intensity, at record `+0x10` (`0x443ff2..0x444003`).
  Intensities above 255 wrap: 369 stores 113, and the source-flag maximum 1058 stores 34.
- **Unmodelled before this round:** the native cue dropped the intensity. Now `emit_collision_spark_cue` keeps the byte on
  the `collision_barrier` event (`CombatCueEvent::volume`), and `collision_spark_gain` applies `audio::original_race_voice_gain`
  (positional voice, unattenuated). Default: the drive loop only emits when a combat-cue consumer is set, and the existing routing
  ignores the byte, so audible behaviour is unchanged.
- **Not modelled:** the record count limit of 100 (`-1` handle, spark skipped), the record's flag bit and the mixer use of the
  byte beyond the gain formula, and the distance attenuation of a positional voice away from the listener.

## 2. Pickups: kinds 20 to 23, respawn, native comparison

### 2.1 Kinds and contact keys (static)

`FUN_0040f060` writes the rear-definition rows (32 bytes each, stack bases `esp+0x124`, `0x1a4`, `0x1c4`, `0x1e4`). The
first dword is the kind (`0x14..0x17`), and the contact key is at row `+0x18`:

| Kind | Row (writer) | Contact key | Dispatch in `FUN_0040fcd0` (jump table `0x410104`, map `0x410134`) | Native |
| --- | --- | --- | --- | --- |
| 20 | `esp+0x124`, kind `0x40f1c5` | 418 (`0x40f1f7`) | `0x40fe00`: `FUN_0040eb50(0)` only; no health, ammo, armor or protection change | none (not placed, see 2.4) |
| 21 | `esp+0x1a4`, kind `0x40f351` | **420** (`0x40f383`) | `0x410034` (Armor Up): health = max, latch cleared, counter, respawn | `armor_pickup`, def 9 |
| 22 | `esp+0x1c4`, kind `0x40f395` | **419** (`0x40f3c7`) | `0x40ffd5` (Ammo Up): `FUN_0040eb50(5)`, `FUN_0040ed20` refill, counter, respawn | `ammo_pickup`, def 10 |
| 23 | `esp+0x1e4`, kind `0x40f3d9` | 421 (`0x40f404`) | `0x410083`: CTF flag branch (carrier and position, sentinel sound) | none (see 3.4) |

### 2.2 Armor Up and Ammo Up, static (kinds 21 and 22)

- **Contact to effect.** Both paths are entered from the object contact dispatch (`FUN_0040f900` at `0x40fa12` calls
  `FUN_0040fcd0`). The object is consumed by `[edi+0x10] = -1`.
- **Armor Up** (`0x410034..0x410081`): `FUN_0040eb50(4)` (`0x410053`), `[vehicle+0xa14] = 0` (low-health latch, `0x41005e`),
  `[vehicle+0x908] = [vehicle+0x904]` (health = max, `0x410068..0x41006e`), counter `pool[+0x58d8]++` (`0x41007b`).
- **Ammo Up** (`0x40ffd5..0x410033`): `FUN_0040eb50(5)` (`0x40fff4`), `FUN_0040ed20` (`0x410003`, refill: front
  `factor*multiplier` for three slots, rear `[960]*[95c]`, extra `[974]`, protection byte `[b8c] = [b09]`, all matching
  `refill_fun_equipment`), counter `pool[+0x58dc]++` (`0x41000f..0x410016`).
- **Sound.** Both continue at `0x4100dc..0x4100f5`: the key is row `+0x18` (419 or 420), positional at the object's
  `(x, y)` (`[edi]`, `[edi+4]`).
- **Native.** `FunRefillWorld::collect` matches: armor sets `current_health = max_health` and clears the latch;
  ammo calls `refill_fun_equipment`. The native uses contact radius `0.05` (`include/mcr/simulation/fun_refill_world.hpp`);
  the original constant was not re-decoded in this round.

### 2.3 Respawn counters (static, resolved this round)

- The coordinator counters `+0x40fe4` (definition 9) and `+0x40fe8` (definition 10) are the pool counters `+0x58d8` and
  `+0x58dc`: the pool is `esi+0x3b70c` (`lea ecx,[esi+0x3b70c]` before `call 0x40f900`, `0x4204e6`), and
  `0x3b70c + 0x58d8 = 0x40fe4`, `0x3b70c + 0x58dc = 0x40fe8`. Earlier reads of `+0x40fe4` looked like a dead loop;
  the increments are the collection counters above.
- Coordinator `FUN_004201b0` (`0x42076c..0x4207bc`, after the contact pass and the destruction bookkeeping): for each count
  it calls `FUN_00422e00(9)` at `0x42077e` and `FUN_00422e00(10)` at `0x42079e`, then resets both counters to 0.
- **Native.** `FunRefillWorld::replace` places one definition-9 object per collected armor and one definition-10 per
  collected ammo, armor first. This matches the order and the counts.

### 2.4 Kinds 20 and 23 are not placed by any decoded placer

- The only direct calls of `FUN_00422e00` in the pinned image are at `0x42077e` (`push 9`) and `0x42079e` (`push 10`). Those are the armor and ammo
  definitions. No call places kind 20 or kind 23 rows, and the rear placer `FUN_0040f900` is a contact pass.
- **Not established:** the placement route of kinds 20 and 23, so neither has a native source object. Kind 20 has no
  effect beyond its statistics; its identity (an item type, its mode) is open.

### 2.5 Statistics shared by kinds 20 to 22 (not gameplay health or ammo)

- `FUN_0040eb50(arg)` (`0x40eb50..0x40ecd4`) updates per-car arrays `+0x980+4*arg` (count), `+0x9a4` (streak) and `+0x9c8`
  (`(3 * [+0x8b8] - count) / 2`), and `+0xaf4` (score counter) according to the mode `[+0xaec]`. It queues key **422** only for
  `arg = 2` (`0x40ebe8`, positional), which is the destruction path (`FUN_0040d380` calls it with 2 at `0x40d436`).
- The arrays feed the Fun scoring (`+0xaf4` read at `0x420739`). `FunModeScore` covers the scoring side; this round did not
  check that each argument's stat matches the native score rules.

## 3. Sound keys 362, 417, 418, 421

### 3.1 Key 362: race segment tracked sound (`FUN_0040c9f0`, per car, from the coordinator `0x420685`)

- **Gate** (`0x40cc54..0x40cc5d`): `cmp [esi+0xac0], 1; jle` skips the routine unless `[+0xac0] > 1`. `+0xac0` is set
  from a setup record at `0x40d4e2` (lap count in the race setup, inferred).
- **Start** (`0x40cc63..0x40cca2`): while the segment index `[+0xb98]` (signed byte, written at `0x420a99`) is below
  `[+0xac0] - 1`, it enqueues key 362 **positional** at the car position (`0x40cc85..0x40cca2`) and sets its volume in the same
  tick: `trunc(255 / float(1 + 2 index / count))` (`0x40ccd2..0x40cce8`). The helper `segment_tracked_volume_byte` implements it.
- **Correction to the cue table.** The handle is kept only in `edi` for the volume call (`0x40ccf5`); it is not stored in any
  field, and the `0x40cd5d` path clears `+0xadc` only. So the routine enqueues a **new** 362 record every tick in which
  the gate holds, each with its own volume. "Tracked sound" in the earlier note is not right; "per-tick positional enqueue" is the
  decode.
- **Finish** (`0x40ccfc..0x40cd1f`): key 363 (`push 0x16b`) at `0x40cd1a`. Key 419 (`push 0x1a3`, `0x40cd4d`) is played when
  `[+0xabd] != 0` (`0x40cd21..0x40cd27`); the gate for the 363 branch was not re-read in this round. Neither key is wired.
- **Not wired.** This is the race lap path; the Fun combat session does not reach a multi-lap state in the observed runs, and
  the segment writer at `0x420a99` is in the race coordinator. The volume rule is native-tested (`combat_cues_test`).

### 3.2 Key 417: type-2 hazard loop (`FUN_0040c150` creates it, `FUN_0040c280` drives it)

- `FUN_0040c150` (per car, from `0x41ffab`) creates six persistent records and stops each one: 380 (`+0xa78`), 365 (`+0xa74`),
  370 (`+0xa70`), 415 (`+0xa7c`), **417** (`+0xa80`); each with volume `0xff` and flag 1 (`0x40c25d`, `0x443d40`).
- **Start and stop gate** (`FUN_0040c280`, `0x40c396..0x40c3f9`, `0x40c3fb..0x40c41e`): plays the 417 record while the car is
  alive (`[+0x795]`) and the hazard counter `[+0x7ac]` is nonzero; stops it on the tick after the counter clears.
- `[+0x7ac]` is a copy of the type-2 cooldown `[+0x7a8]` taken before its decrement each tick (`0x409568`, `0x409571`).
  `FUN_0040e550` (the type-2 hazard hit) arms `[+0x7a8] = 120/5 = 24` on a hit and only when it is zero (`0x40e581`).
- **Static reading.** After a type-2 hit the loop 417 plays for about the 24 ticks of the cooldown. Its gain is set by
  `FUN_0040c280` (not decoded here); the record starts at volume `0xff`.
  Hazard D3 (`MCR-13-COMBAT-PRESENTATION.md`, "no hazard key") is therefore wrong: the hazard's sound is this loop.
- **Not wired.** The cue table is event based, while this is a persistent loop; wiring needs a loop start and stop
  presenter and the pre-decrement flag, which `original_physics.cpp` does not expose. Runtime playback is unverified.

### 3.3 Key 418: attack-bonus stat pickup (kind 20)

- Contact key 418 (row kind 20) with the `FUN_0040eb50(0)` statistics only (`0x40fe1b`). No health, ammo, armor or
  protection change, no respawn. Its placer is not identified (section 2.4). Not wired.

### 3.4 Key 421: CTF flag pickup (kind 23)

- The kind 23 branch (`0x410083..0x4100f5`) stores the **car index** at pool `+0x58e0`, which is coordinator `+0x40fec`
  (`0x4100ad`, `mov [esi+0x58e0], ecx`). The coordinator reads `[esi+0x40fec]` at `0x4207ae` for the flag carrier, and
  `0x42087b` resets it to `-1`. So kind 23 is the flag pickup; the carrier assignment is at `0x4207ae..0x4207ee`.
- The object's position is copied to `+0x58e4..+0x58ec` (`0x41008c..0x4100a1`); no reader was found in the pinned image.
- Sound: key 421 with the sentinel coordinates `0x501502f9` (non-positional, `0x4100a8`, `0x4100b3`).
- **Native.** `FunFlagWorld` models the pickup and the capture, but it reports no sound event, and its pickup is not exposed.
  Wiring 421 needs a pickup event from `FunFlagWorld` (not in this round's owned files) and a live capture. Not wired.

### 3.5 Keys 380 and 415

- Persistent loops with the same creation pattern (`0x40c16f`, `0x40c223`). Already wired as `static_loop_record`; no change.

## 4. Scope: other cars firing in normal Fun play (decision)

- **Computer cars are a Versus option.** The computer-opponent count is `8 - <count>` (`0x44d8a0`, options routine
  `0x44d800`); the slider appears only when the flag `[+0x16d4]` is set. `FRONTEND-LOCAL-PLAYERS.md` records Versus as the
  only mode with a computer slider and Fun as "Select a course" titled `Fun tracks` with no record fields ("Start of the last
  player" table). The caller that sets the flag was not traced in this round.
- **Fun car count.** `FUN_004229f0` stores the car count `+0x40ffc` from the descriptor's first word (`0x422a46`, `mov [esi+0x40ffc], eax`).
  The frontend that fills that word was not traced; `FRONTEND-LOCAL-PLAYERS.md` describes the human-player combos.
- **Fire input per car.** A car fires from its own participant key record (slot `i`). The slots start unbound except slot 0
  (`FUN_00429c10`, `0x42a000`; D-33). So with the default bindings only player 1 can fire.
- **Decision.** Normal Fun play does **not** include other cars firing without a human. A second car in Fun is a second
  local human (slot `i`), and it fires only after the user binds its keys in the Controls screen. No AI is involved.
  The `D-33` wording "AI cars included" applies to Versus only and is corrected in `docs/DEVIATIONS.md`.
- **Native scope.** Solo Fun is one car. A second human needs per-slot drive and rear mappings and an input route to that car;
  the native has only the three front fire keys of the hosted fixture (`local_fire_participant`, D-33). Nothing was added in
  this round, and no AI was added.
- **Open.** The caller that sets `[+0x16d4]` for Fun was not traced; the claim rests on the observed Fun screens.

## 5. Native changes in this round

| File | Change | Test |
| --- | --- | --- |
| `include/mcr/simulation/vehicle_collision.hpp` | `original_restitution_term` (`x = -1` for `c < -1`), `original_spark_volume_byte` | `vehicle-collision` (`test_restitution_term`, `test_spark_volume_byte`) |
| `src/simulation/vehicle_collision.cpp` | uses `original_restitution_term` (the only behaviour change is `c < -1`) | `vehicle-collision` |
| `tests/simulation/vehicle_collision_test.cpp` | `test_separating_contact` (c > 0, zero damage, no spark, reflected normal speed), `test_unequal_mass`, `test_restitution_term`, `test_spark_volume_byte` | `vehicle-collision` |
| `include/mcr/simulation/combat_cues.hpp`, `src/simulation/combat_cues.cpp` | `CombatCueEvent::volume`, `emit_collision_spark_cue`, `collision_spark_gain` | `combat-cues` (`test_collision_spark_event_and_gain`) |
| `src/app/native_original_drive_loop.cpp` | sparks emitted with `emit_collision_spark_cue` (intensity kept) | `fun-vehicle-collision-pass` (unchanged), build |
| `include/mcr/audio/combat_cues.hpp`, `src/audio/combat_cues.cpp` | `segment_tracked_volume_byte` (key 362 rule, not wired) | `combat-cues` (`test_segment_tracked_volume`) |

No inventory file, generated JSON or manual-review adjudication changed.

## 6. Validation

- `cmake --build --preset dev`: built.
- `cmake --preset core && cmake --build --preset core`: built.
- `ctest --preset dev -E "renderer|smoke|ghosting|mcr06-canonical|headless-runner|qa-harness-local|viewer"`: 98 of 99 passed on the first run. The failure was `inventory-audit-check` (stale `reconciliation.json` after the new evidence file), fixed by regeneration; re-run of that test and the touched tests (`combat-vehicle-collision`, `vehicle-collision-extents-local-asset`) passes. `native-race-projection-local-capture` skipped (local-asset convention).
- `ctest --preset core` with the same exclusions: 96 of 96 run tests passed; `msd-local-asset` disabled and `native-race-projection-local-capture` skipped (existing conventions).
- `python3 analysis/scripts/check_docs.py`: passed.
- `python3 analysis/scripts/mcr_preservation_audit.py` then `--check`: current; only `analysis/inventory/reconciliation.json` changed.
- Not run: any Wine, Xvfb, GUI or viewer test; no runtime capture of the separating branch, the spark or key 417/362 playback.

## 7. Open items after round 13

1. Key 417 (hazard loop): wiring needs a persistent-loop presenter and the pre-decrement cooldown flag; runtime playback not captured.
2. Key 362: race-lap path only; trigger and the per-tick enqueue behaviour are static; no runtime playback.
3. Key 418: the placer of kind 20 is not identified.
4. Key 421 (CTF flag pickup): needs a pickup event from `FunFlagWorld`; the carrier path is static.
5. Spark: the 100-record limit, the mixer use of the volume byte and the attenuation are not modelled; no runtime spark capture exists.
6. Separating branch: decoded as a velocity reflection with `e = 0.95` and zero damage; no runtime capture of a separating contact exists.
7. Contact radius `0.05` of the pickups and the Fun statistic arguments of `FUN_0040eb50` are not re-decoded in this round.
8. The caller that sets the computer-slider flag for Fun is not traced; the multi-car scope decision rests on the observed screens.
