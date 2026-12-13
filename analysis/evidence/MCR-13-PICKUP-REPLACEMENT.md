---
title: "MCR-13 pickup replacement, Ammo Up, Armor Up and flag pickups (static audit and natural captures)"
summary: "Static x86 audit of the Ammo Up, Armor Up and CTF flag pickups and of the replacement placement (FUN_00422e00), with natural original drive-overs on world 41, the x87 rounding model that makes seven captured replacements bit-exact, and the open items."
category: evidence
status: current
tags:
  - evidence
  - combat
  - equipment
  - pickups
  - mcr-13
---

# MCR-13 pickup replacement and natural pickups

Scope: section 5 of the [parity matrix](MCR-13-PARITY-MATRIX.md#5-pickups). Covered: Ammo Up (definition 10, key 419), Armor Up (definition 9, key 420), the CTF and Keep flag (definition 11, key 421), and the replacement that follows a collected pickup (key 423). Binary: AsphaltDuell.exe, SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Run directories are under the ignored `analysis/raw/qa-harness/`.

Labels: **observed** (original capture), **static** (x86 reading only), **inferred**, **unverified**.

## 1. Static audit (static)

| Item | x86 reading | Native counterpart |
| --- | --- | --- |
| Armor Up (key 21) | `0x410034..0x410081`: clears the low-health latch `+0xa14`, sets health `+0x908 = +0x904`, consumes the object, `+0x58d8++`; event 4 | `fun_armor_up_pickup`, `FunRefillWorld::collect` |
| Ammo Up (key 22) | case entry `0x40ffd5` pushes event 5 and calls `0x40eb50`; the refill call `FUN_0040ed20` at `0x410003` has no full or empty test before it; the object is consumed and `+0x58dc++` | `refill_fun_equipment` (absolute, idempotent) |
| Flag (key 23) | `0x410083..0x4100ad`: deactivates the object, stores its position and car index in `+0x58e4/+0x58e0`, enqueues key 421 unpositioned at `0x4100f5`; no RNG draw, no banner | `FunFlagWorld::flag_collected_by` |
| Positioned sound tail | `0x4100dc..0x4100ef` pushes the object XY and calls `0x443e10` (keys 419, 420, 423) | positioned cue callback |
| Replacement | the coordinator reads the pending counts `+0x58d8` (armor) and then `+0x58dc` (ammo) at `+0x40fe4` and `+0x40fe8`; the counts reset after placement | `FunRefillWorld::replace` (armor 9, then ammo 10) |
| Contact gate | `FUN_0040cf60` returns false when the car `+0x795` is 0 (inactive or destroyed) | `original_object_contact(..., require_active)` |

Placement `FUN_00422e00`, per attempt, in call order: face index (`next_fun_objective_random`, then `fun_objective_candidate_index`), weight `a`, weight `b`, weight `c`. It retries up to ten times while a participant is within the proximity predicate `FUN_0040d7c0`. The native predicate is `|dz| <= 0.15` and `dx^2 + dy^2 <= 0.16`. The double threshold at `0x45c578` is not fully decoded, so these constants are unverified against the binary.

x87 path of the weights and blend (static, from the `fild`, `fmul`, `fadd`, `fstp` sequence):

- `a` and `b`: `fild rng; fmul [0x45cf98]; fadd [0x45c4ec]; fstp DWORD`, so each is rounded to float32 once. `0x45cf98` = 1.831110603234265e-05 (bits `0x37999acd`); `0x45c4ec` = 0.2f (`0x3e4ccccd`).
- `c`: the same expression stays unrounded on the x87 stack (80-bit).
- Edge interpolants `P` and `Q`: extended sums of products, each stored as float32.
- Output x, y, z: `(1 - c) * P + c * Q`, stored as float32 at `[esp+0x34..0x3c]`.
- `0x45c394` = 1.0 and `0x45c374` = 0.01f. The role of 0.01 in placement is unverified.

`place_fun_refill` mirrors this with `long double`. On GCC and Clang for x86-64 that is the 80-bit x87 format. MSVC's `long double` is 64-bit, so the last bit can differ there (DEVIATIONS.md, D-40).

## 2. Natural and prepared captures (observed)

Health is read from `fun_state.bin` word 17 at the tick before and at the pickup tick.

| Run | Pickup | Tick | Key | Replacement (423) | Observed state change |
| --- | --- | ---: | ---: | ---: | --- |
| `mcr13-r37-armor-pickup-a` | Armor Up, prepared | 500 | 420 | 500 | health 20 to 60 |
| `mcr13-r38-ammo-pickup-a` | Ammo Up, prepared (purchased Laser) | 650 | 419 | 650 | health 60 unchanged |
| `mcr13-pickup-route-f` | Ammo Up, depleted, natural | 1011 | 419 | 1011 | ammo 0 to 1 (fire 1 to 0 at tick 366) |
| `mcr13-pickup-route-f` | Armor Up, natural | 1777 | 420 | 1777 | health 38 to 60 |
| `mcr13-pickup-route-d` | Armor Up, natural (not targeted) | 2098 | 420 | 2098 | health 55 to 60 |
| `mcr13-pickup-route-d` | Ammo Up, full ammo, natural | 3178 | 419 | 3178 | ammo 1 unchanged; health 57 unchanged |
| `mcr13-pickup-route-d` | Armor Up, natural | 3858 | 420 | 3858 | health 57 to 60 |
| `mcr13-pickup-flag-audio-a` | Armor Up, natural (not targeted) | 2142 | 420 | 2142 | health 50 to 60 |
| `mcr13-pickup-flag-audio-a` | Armor Up, natural (not targeted) | 3205 | 420 | 3205 | health 53 to 60 |
| `mcr13-pickup-flag-audio-a` | CTF flag, natural | 2540 | 421 | none | carrier `0xffffffff` to 0 at 2540; RNG and call count unchanged (141) |

Notes:

- A full-ammo Ammo Up drive-over (3178) still plays key 419 and places a replacement (423). Ammo does not change. Static reading agrees: `0x40ffd5` has no full check.
- Every natural Armor Up above restores to 60 from 38, 50, 53, 55 or 57. A natural pickup at full health (60) was first captured in round 211 (`mcr13-c49-oil-a`, tick 576, world 49): health stays 60 and keys 420 and 423 play in the same tick. Health is set to the maximum by the static reading.
- The flag pickup draws no RNG. Key 421 appears once, at tick 2540, unpositioned, in the same tick as the carrier change.
- The pickup driver's own event log records the flag pickup at tick 2544 (its poll), while the state and the audio trace record tick 2540. The state and audio ticks are used.

## 3. Replacement placement against the original (observed and native)

`tests/fun/fun_pickup_replacement_asset_test.cpp` (CTest `fun-pickup-replacement-local-asset`; asset-gated, status 77 skip when the DAT is absent) runs `place_fun_refill` on the canonical world-41 course from each captured pre-state RNG and car set. Its seven vectors are:

| Vector | Face | x bits | y bits | RNG after | Draws |
| --- | ---: | --- | --- | --- | ---: |
| r38-ammo-tick650 | 281 | `0xc052ce91` | `0x40884352` | `0x139a43b4` | 4 |
| r37-armor-tick500 | 366 | `0x40619785` | `0xc0aee190` | `0x5447014a` | 4 |
| pickup-d-armor-tick2098 | 279 | `0xc09fb8d1` | `0x4086372f` | `0x884adf07` | 4 |
| pickup-d-ammo-tick3178 | 326 | `0xbfbc849a` | `0x40ba1c64` | `0xc1e0e1fb` | 4 |
| pickup-d-armor-tick3858 | 89 | `0x40a9a358` | `0xbeb51fcf` | `0x7050112f` | 4 |
| pickup-f-ammo-tick1011 | 264 | `0x3fc014f6` | `0xc0eab060` | `0x8efaddfc` | 4 |
| pickup-f-armor-tick1777 | 50 | `0xc0a50f77` | `0x3dc4f2a3` | `0x56481d80` | 4 |

Before the x87 model, x and y differed by 1 ULP in several vectors while the face index and RNG already matched. With the staged rounding in section 1, all seven vectors match in x, y, RNG and draw count, and the test passes. Every captured replacement used exactly one attempt (four draws), so the proximity retry is not exercised by any capture. Z is not in the audio trace and is not compared.

The flag run's two other key 423 placements (2142, 3205) are observed but not native-compared, because the car set for those ticks was not extracted into the test.

## 4. Contact checks (no DAT needed)

- Armor Up, `check_captured_armor_contact` in the same test: with the captured tick-1776 and tick-1777 poses and the object at its stored XY, `original_object_contact` returns no contact at 1776 and contact at 1777. Margins are 0.0075 outside and 0.0009 inside.
- Ammo Up at tick 1011 lies within 5e-10 of the vertical window `|vertical| <= 0.02`. It is not pinned because float32 telemetry cannot settle it.
- Flag: the captured onset at tick 2540 fits the native pickup radius 0.05 (`src/simulation/fun_flag_world.cpp`, lines 51 and 134). Tick 2539 is 0.0025 outside and tick 2540 is 0.006 inside. Reconciled in round 211 ([MCR-13-REAR-POOL-LIMITS.md section 23](MCR-13-REAR-POOL-LIMITS.md#23-course-hazard-oil-capture-flag-and-object-contact-formula-round-211)): 0.05 is the flag's definition radius (dispatch row `+0x10`); the car extent is `+0x7e0` (0.0452568), and 0.0892 is the half-length `+0x80c`, which the capture-line probes use. With 0.0892 as the extent, the flag would be touched at tick 2534, six ticks before the observed onset.

## 5. Verification

- `cmake --build --preset dev` and `ctest --preset dev`: 130 tests, 100% passed, one skipped (`native-race-projection-local-capture`). `fun-pickup-replacement-local-asset` passes.
- `cmake --build --preset core` and `ctest --preset core`: 123 tests, 100% passed, two not run (`msd-local-asset` disabled in this preset, `native-race-projection-local-capture` skipped).
- Headless runs: the runner requires its isolation smoke test before launch (AGENTS.md); a standalone smoke run passed earlier in this session. The flag run restored the profile (`PROFILE_RESTORED True`); the route-driver runs were not separately re-checked for profile restore.

Reproduce (native test):

```sh
cmake --build --preset dev --target mcr_fun_pickup_replacement_asset_tests
./build/dev/mcr_fun_pickup_replacement_asset_tests extracted/asphalt-duell/datfile.dat
```

Reproduce (original captures; the runner is `analysis/qa_harness/run-mcr03-wine.sh`, bounded and headless):

```sh
python3 analysis/qa_harness/fun_pickup_route_driver.py --name <run> --max-tick 6000 --iso /mnt/asphalt
python3 analysis/qa_harness/fun_ctf_route_driver.py --world 41 --captures 1 --max-tick 4000 --name <run> --audio-trace --iso /mnt/asphalt
```

## 6. Open items

- Destroyed or EMP-disabled pickup refusal: static only (the `+0x795` gate in `FUN_0040cf60`). No capture.
- Armor Up at full health: observed in round 211 (`mcr13-c49-oil-a`, tick 576: health 60 before and after, key 420 and replacement 423 in the same tick; contact margins in section 23). The health-maximum step is still static only.
- Extra and rear refill slots: not observed. Only the front Laser refill is observed; the per-slot rules remain in [MCR-13-EQUIPMENT-CAPACITY.md](MCR-13-EQUIPMENT-CAPACITY.md).
- Replacement Z: not compared (the audio trace has no Z). The live pool shows Ammo Up objects at Z 0.01 and Armor Up objects at Z 0 in the captured pool; the native Z for replacements is unverified.
- Proximity retry (`FUN_0040d7c0`, threshold at `0x45c578`): no capture exercises it.
- Flag cue: the enqueue tick is observed; audible playback is not. The flag has no banner, so no HUD text is expected (static).
- Ammo up! and Armor up! banner text: not captured in this round (layout is covered by the `FUN_0043d5a0` row).
- Worlds: every natural pickup here is on world 41.
