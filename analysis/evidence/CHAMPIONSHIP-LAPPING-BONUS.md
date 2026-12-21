---
title: "Championship Lapping Bonus instruction-level investigation and reconstruction"
summary: "Exact x86 reconstruction and Unicorn verification of the circuit Lapping Bonus trigger, retired-peer guard, event-2 audio/timer handler, DAT 237 HUD banner, and +500 credit settlement."
category: evidence
status: current
tags:
  - championship
  - lapping-bonus
  - versus
  - audio
  - hud
  - evidence
---

# Championship Lapping Bonus investigation and reconstruction

## Scope and provenance

- **Canonical executable:** `original/asphalt-duell/AsphaltDuell.exe`, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- **Canonical archive:** `extracted/asphalt-duell/datfile.dat`, SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- **Image base:** `0x400000`. Disassembly produced locally with `objdump -d -M intel`.
- **Differential execution:** Unicorn 2.1.4 running the pinned x86 instructions directly (`FUN_0040eb50` and magic signed divide boundaries). Live Wine ISO capture was skipped because `/mnt/asphalt` is unmounted on this host.

## Observed behavior (x86 instructions)

### Race initialization
- `FUN_0041fc90` (`0x41fcc6..0x41fcd3`): zeroes the `8 x 8` `int32_t pair_max[8][8]` table at `coordinator + 0x2afbc` (`0xabef * 4`).
- `FUN_0041fce0` (`0x41fdcf..0x41fddf`) and `0x42295d..0x42296d`: initializes each car with `laps_started (+0xac4) = -1`, `laps_required (+0xac8) = L`, `route_remaining (+0xacc) = 0`, `checkpoints (+0xad4/+0xad8) = total_checkpoints`.
- `FUN_0040d440` (`0x40d5dc..0x40d5f8`): initializes all 9 event slots (`0..8`) with `count (+0x980[e]) = 0`, `combo (+0x9a4[e]) = 0`, `timer (+0x9c8[e]) = -1`.

### Per-tick trigger (`FUN_004201b0`, `0x42068a..0x4206d0` and `0x420a82..0x420b1d`)
- Active in all non-Fun modes (`[esi+0x16d8] != 2`: selectors 1, 5, 6, and selector 3 where `N = 1` skips all pairs).
- Computes per-driver signed key:
  `key[i] = (int32_t)((uint32_t)(laps_required - laps_started) * 1'000'000U + (uint32_t)route_remaining)`.
- Iterates `i = 0..N-1`, `j = 0..N-1`:
  - Skips `i == j` (`0x420aba..0x420abc`).
  - `gap = (int32_t)((uint32_t)key[j] - (uint32_t)key[i])` (`0x420abe..0x420ac7`).
  - `lead = gap / 1'000'000` via signed magic multiply `0x431bde83`, `sar edx, 18`, plus sign bit (`0x420ac9..0x420ae1`).
  - Skips if `lead <= pair_max[i][j]` (`0x420ae3..0x420ae5`).
  - **Retired/disconnected guard (`0x420ae7..0x420aee`):** checks `BYTE PTR [car[j] + 0xb0a] == 0`. `car+0xb0a` is set to `1` only at `0x44818d` (network peer disconnect/retire). If nonzero, skips **without** updating `pair_max[i][j]` and **without** calling `FUN_0040eb50(2)`.
  - Otherwise stores `pair_max[i][j] = lead` and calls `FUN_0040eb50(car[i], 2)` (`0x420af0..0x420af8`).

### Event handler and audio (`FUN_0040eb50`, `0x40eb68..0x40ebf3`)
- In circuit mode (`car+0xaec == -1`), event `esi == 2`:
  - Increments `car+0x988` (event-2 count).
  - If `car+0x9d0 <= 0`, zeroes `car+0x9ac` (combo); increments `car+0x9ac`.
  - Sets `car+0x9d0 = (3 * car+0x8b8) / 2` = `180` ticks (`1.5 s` at 120 Hz).
  - Enqueues positional sound `0x1a6` (**DAT 422**, 41,692 bytes) via `0x443e10` at `(float(car.pos_x), float(car.pos_y))` (`0x40ebbe..0x40ebed`).
- `0x40ebae: cmp esi, 0x2; jne 0x40ecd1` proves **only event 2 (Lapping Bonus)** plays sound 422 in `FUN_0040eb50`. Event 1 (Attack Bonus) is silent in `FUN_0040eb50` (earlier `src/audio/combat_cues.cpp` mislabeled `0x40ebe8` as `attack_bonus`).
- Fun modes (`car+0xaec` in `{0, 1, 2}`) ignore event 2 completely.

### Timer decay (`FUN_00408590`, `0x4095e9..0x4095fe`)
- Decrements all 9 event timers (`car+0x9c8[0..8]`) unconditionally by 1 (no floor clamp) only when `car_active != 0` (`0x408527`), before destruction, checkpoint, rank, and lapping passes on that tick.

### Settlement (`FUN_0041b1c0`, `0x41b35d..0x41b36f`)
- Multiplies event-2 count (`car+0x988`) by `500`, placing the result in row `fields[6]` -> `Extras` -> `Total` -> participant credits (`+0x4c`). Points (`+0x50`) are unaffected.

### HUD banner (`FUN_0043d5a0`, `0x43d954..0x43da15`; loaded at `0x43b5a7..0x43b5ac`)
- Sprite `hud+0x2c4` = English **DAT 237 (`0xed`)**, `172 x 26`, text `Lapping Bonus!` (German: DAT 247 `0xf7`, `135 x 46`).
- Vertical stack order from `layout.banner_y` (cap `y_offset + h + 2 <= 219` / `0xdb`):
  1. Attack Bonus (DAT 236 + optional `x2..x9`)
  2. Wrong Way (DAT 235, blinking red)
  3. Last Lap (DAT 233, blinking red)
  4. False Start (DAT 240, blinking red)
  5. **Lapping Bonus (DAT 237, color fade `0xffb000 -> 0xffffff` via `(timer * 255) / 180`, no combo digit drawn)**
  6. Cash Bonus (DAT 238, color fade)
  7. Armor Up (DAT 239, color fade)
  8. Ammo Up (DAT 234, color fade)

## Edge-case matrix (observed from x86)

| Edge case | Observed behavior | Native implementation |
| --- | --- | --- |
| Start-line crossing vs stationary car | `key[A] = L*1M + route_length`, `key[B] = (L+1)*1M`, `gap < 1M => lead = 0` (no bonus) | `VersusResults::update` |
| Completing full lap past stationary car | `gap = 2M - route_length => lead = 1` (awards at start/finish line) | `VersusResults::update` |
| Multi-lap single-tick jump (`0 -> 2` or `1 -> 3`) | `pair_max[i][j]` jumps directly to `lead`; event 2 fires once (`+500`) | `VersusResults::update` |
| Lap recovery / position trading | `pair_max[i][j]` never decreases; re-reaching old `lead` does not re-award | `VersusResults::update` |
| Being lapped | `gap < 0 => lead <= 0 <= pair_max[j][i]`; never awards | `VersusResults::update` |
| Multiple opponents lapped same tick | Fires event 2 for each qualifying `(i, j)` in ascending `(i, j)` order; stacks combo, resets timer to 180, enqueues sound 422 per pass | `RaceDrivers::step` |
| CPUs lapping humans or CPUs | No human/CPU filter; awards `+500` credits to CPU budget and enqueues positional sound 422 at CPU `(pos_x, pos_y)` | `RaceDrivers::step` |
| Retired / disconnected opponent (`car[j]+0xb0a != 0`) | Skipped without updating `pair_max[i][j]` or firing event 2 | `VersusResults::update` (`drivers[j].retired`) |
| Destroyed / respawning lapper or lapped car | Lapping loop does not check `car_active`; lapper timer pauses while `car_active == 0` (`0x408527`) | `VehicleFleet::move_and_interact` + `RaceDrivers::step` |
| Reverse driving / out-of-order checkpoints | `FUN_0040c9f0` decreases `route_remaining` and increments `laps_started` only on valid forward checkpoints | Existing `TimeTrialSession` |
| Post-finish 600-tick runout | `FUN_004201b0` continues running through runout; lapping bonuses still trigger and settle | `VersusResults::update` |
| Fun modes (`mode == 2`) | Event 2 ignored completely in `FUN_0040eb50` | `FunDrivers` (unchanged) |

## Verification status

- **Level 3 (Behavioral equivalence — Unicorn x86):**
  - 7/7 `FUN_0040eb50` scenarios passed (circuit event 2 first, combo stack, post-expiry combo reset, circuit event 1 silent, Fun modes 0/1/2 ignored).
  - 13/13 signed divide magic-constant boundary cases passed (`-2000001..3500000`).
- **Asset-free CTest regression coverage:**
  - `tests/versus/versus_results_test.cpp`: start-line non-trigger, retired skip without latching `pair_max`, recovery non-re-award, multi-lap single-tick jump, being lapped, CPU lapping human & CPU in ascending `(i, j)` order, `+500` Extras settlement, runout lapping, next-race reset.
  - `tests/audio/combat_cues_test.cpp`: `CombatCue::lapping_bonus -> 422`, `CombatCue::attack_bonus` silent in `FUN_0040eb50`.
  - `tests/render/time_trial_hud_test.cpp`: full 8-banner `FUN_0043d5a0` stack order, DAT 237 fade/centering/no-combo.
  - `tests/app/native_race_hud_test.cpp`: single-view `HudFrame` Lapping Bonus placement.
- **Unverified / limitations:**
  - Live Wine ISO differential capture was not run because `/mnt/asphalt` is unmounted on this host.
  - `German` DAT 247 banner loading follows the same locale gap as other HUD sprites (native loads the pinned English sprite set).
