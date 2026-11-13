---
title: "MCR-10 Vehicle Physics and Attributes Evidence"
summary: "Pinned-binary static reconstruction of the 8-model attribute table, UI stat normalization, +0x8b8=120 divisor, driver update call graph, +0x8b4 grip/slide state, and FUN_0040b460 skid-mark trigger."
category: evidence
status: current
tags:
  - mcr-10
  - vehicle-dynamics
  - attributes
  - skid-marks
---

# MCR-10 vehicle physics and attributes evidence

## Scope and reference identity

- `AsphaltDuell.exe` SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Image base: `0x00400000` (RVA = VA - `0x00400000`).

All claims below distinguish **observed** (directly verified in x86 disassembly, binary bytes, or isolated runtime memory), **inferred**, and **unverified**.

## Observed static attribute table (`0x0046c8b0`) and UI metrics (`FUN_0044fc20`)

**Observed:** `FUN_0044edf0` (RVA `0x4edf0`) indexes an 8-entry, 28-byte-stride table at VA `0x0046c8b0` (file offset `0x6c8b0`). Localization strings at VA `0x46af38`–`0x46b1b8` identify the 8 models:

| Model | Name (DE / EN) | `+0x00` float | `+0x04` float | `+0x08` float ($k_{\text{drag}}$) | `+0x0c` float ($k_{\text{roll}}$) | `+0x10` float (Steer) | `+0x14` float (Pitch) | `+0x18` int32 (Armor) | `FUN_0044fc20` double |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | Micro / Micro | `5.00` | `9.00` | `0.60` | `0.14` | `15.00` | `70.00` | `3` | `2.1407098972002` |
| 1 | Kleinwagen / Small car | `1.97` | `8.80` | `0.18` | `0.10` | `15.00` | `70.00` | `3` | `2.5244183386759` |
| 2 | Straßenkreuzer / Streetcruiser | `1.70` | `8.00` | `0.10` | `0.08` | `12.00` | `70.00` | `4` | `2.9782319392569` |
| 3 | Kleinlaster / Pickup | `3.30` | `13.00` | `0.28` | `0.15` | `20.00` | `70.00` | `5` | `2.4011024950299` |
| 4 | Transporter / Van | `3.00` | `12.00` | `0.22` | `0.10` | `15.00` | `70.00` | `5` | `2.6132301710338` |
| 5 | Multi / Multi | `3.50` | `10.00` | `0.16` | `0.10` | `15.00` | `70.00` | `4` | `3.0243482724690` |
| 6 | Meloreas / Meloreas | `3.60` | `11.00` | `0.15` | `0.10` | `13.00` | `70.00` | `4` | `3.2023528679530` |
| 7 | Hengst / Stallion | `3.80` | `10.00` | `0.12` | `0.10` | `11.00` | `70.00` | `4` | `3.4496250163192` |

**Observed (UI stat bars at `0x4029ae`–`0x402ba0`):**
1. Armor (`Panzerung`): `table[+0x18]` normalized over `[3.0, 5.0]`.
2. Traction (`Bodenhaftung`): `FUN_0044fc20(model)` min/max normalized across all 8 models (`[2.1407, 3.4496]`). Note that `FUN_0044fc20` is called only by the UI (`0x401a93`, `0x402a0e`, `0x402aad`), not by `FUN_00407ce0` or `FUN_00408590`.
3. Acceleration (`Beschleunigung`): `table[+0x04] / pow(FUN_0044fc20(model) * 0.5, 1.1)` min/max normalized across all 8 models.
4. Speed (`Geschwindigkeit`): `table[+0x00]` min/max normalized across all 8 models (`[1.70, 5.00]`).

**Observed (driver initialization in `FUN_00407ce0`, RVA `0x7ce0`):**
- `[esi+0x848]` (`double`) = `(double)table[+0x00]`
- `[esi+0x850]` (`double`) = `(double)table[+0x08]`
- `[esi+0x858]` (`double`) = `(double)table[+0x0c]`
- `[esi+0x868]` (`float`) = `table[+0x04]`
- `[esi+0x86c]` (`float`) = `table[+0x10]`
- `[esi+0xaac]` (`int32`) = `ftol(table[+0x14] * 44100.0f / 100.0f)`
- `[esi+0x904]` (`int32`) = `table[+0x18] * 20`
- `[esi+0x7cc]` = `-0.2f` (`0xbe4ccccd`), `[esi+0x7d0]` = `+0.2f` (`0x3e4ccccd`) (axle offsets; wheelbase = `0.4`).
- `[esi+0x8b4]` = `1`, `[esi+0x8b5]` = `1`.

## Integration divisor `+0x8b8` and update call graph

**Observed:** `FUN_0041fc50` at VA `0x41fc6e` pushes `0x78` (`120`) to `FUN_00407ca0`, which stores `120` in `[ecx+0x8b8]`. Runtime memory sampling across 5,031 + 5,052 samples confirms `[driver+0x8b8] == 120` on every tick.

**Observed per-tick update order in `FUN_004201b0` (RVA `0x201b0`):**
1. Countdown/frozen check (`0x4201c8`–`0x420213`).
2. AI control generation (`FUN_00403870` for non-human drivers).
3. Vehicle dynamics update (`FUN_00408470` -> `FUN_00408590` for each active driver; driver stride `0xbb8` = 3,000 bytes at `coordinator+0x234b8`).
4. Pairwise inter-vehicle collision (`FUN_0040d9b0`).
5. Ground/wall collision dispatch (`FUN_004117c0`).
6. Per-driver post-collision finalization (`FUN_0040b460`, `FUN_0040c280`, `FUN_0040c8a0`, `FUN_0044ce00`, `FUN_0040c9f0`).
7. Checkpoint/lap progression (`[edi+0xac8] - [edi+0xac4]`).

**Observed input sampling (`FUN_00447f50` -> `FUN_0040d2b0`):**
- `FUN_00447f50` runs every 6 simulation ticks (`+0x5b5 % 6 == 0`), reads slots `0, 2, 1, 3` via `FUN_0042aa70`, scales `(slot0 - slot2) * 0.01f` and `(slot1 - slot3) * 0.01f`, and passes them to `FUN_0040d2b0(driver, steer, throttle, buttons)`.
- `FUN_0040d2b0` writes `[ecx+0x894]` and `[ecx+0x898]` directly when recovery timer `[ecx+0x878] <= 0`, or applies exponential smoothing with `alpha = [ecx+0x880]` when `[ecx+0x878] > 0`.

## Grip/sliding state (`+0x8b4`) and skid-mark trigger (`FUN_0040b460`)

**Observed in `FUN_00408590` (`0x408e35`–`0x409330`):**
- `0x408e87`–`0x408e9a`: compares `fabs(lateral_accel_candidate)` against `[esi+0x860]`. If `fabs > [esi+0x860]`, clears `BYTE PTR [esi+0x8b4] = 0` (`bl = 0`).
- `0x408eb6`–`0x408ebe`: if `[esi+0x8b4] == 0`, branches to `0x40913e` (sliding physics path); if `[esi+0x8b4] != 0` (`1`), executes `0x408ecc`–`0x40913d` (full-grip drive/yaw path).
- `0x4092c9`–`0x409328` (inside the sliding path): sets `[esi+0x8b4] = 0`, stores `fabs(slip_ratio)` into `DWORD PTR [esi+0xa00]`, and if `|v_lat| < max_grip_dv`, clamps the lateral velocity change and restores `BYTE PTR [esi+0x8b4] = 1` (grip recovered).

**Observed in `FUN_0040b460` (`0x40b573`–`0x40b69e`):**
- `0x40b573`: reads `BYTE PTR [esi+0x8b4]`; if non-zero (gripping), jumps to `0x40b69e` (clears `[esi+0xb30] = 0`, no skid marks).
- If `[esi+0x8b4] == 0` (sliding) AND `[esi+0xa00] > [0x45c4e0]` AND `[esi+0x888] == 0`:
  - Loops over 4 wheels (`[esi+0x8c4]`, stride `0xc`, previous coords `[esi+0xb10]`, stride `0x8`).
  - Calls `FUN_00424f80` on the first sliding tick (`[esi+0xb30] == 0`, then sets `[esi+0xb30] = 1`), and `FUN_00425010` on subsequent sliding ticks.

## C++ implementation and follow-up status (MCR-10)

- **Observed `.rdata` constants verified by `objdump`:**
  - `0x45c4e0` = `50.0f` (skid-mark `slip_ratio` threshold), `0x45c4e4` = `30.0f` (`FUN_00409650` airborne gravity constant), `0x45d9a4` = `0.6f` (mass factor), `0x45c384` = `5.0f` (gravity factor).
  - `FUN_0040d440` Quick Race / default upgrade multipliers: `0x45c568` = `1.17` (`top_speed * 1.17^level`), `0x45c564` = `0.85f` (`base_accel * 0.85^level`), `0x45c560` = `1.23f` (`tire_level`).
  - Dynamic ground shadow (`FUN_00417830` -> `FUN_004138d0` / `FUN_00417050`): computes 3D vehicle mesh XY bounding box rather than reusing a static A1 quad, composited via RGB565 channel halving.
- **Implemented:**
  - `include/mcr/simulation/vehicle_attributes.hpp`, `src/simulation/vehicle_attributes.cpp`, `tests/vehicle_attributes_test.cpp`.
  - `include/mcr/simulation/original_physics.hpp`, `src/simulation/original_physics.cpp` (`OriginalVehicleParameters::from_model_index`, `step_original_vehicle` porting `FUN_00408590`, `FUN_0040a0a0`, `FUN_00409650`, and `FUN_0040b460`, plus `SkidMarkPool` with 5,000-entry O(1) swap-with-last eviction).
  - `make_native_drive_shadow_source_from_bounds` and `native_original_world_raster_camera` in `include/mcr/render/native_drive_scene.hpp` / `src/render/native_drive_scene.cpp`.
  - 3D `pitch`/`roll`/elevation support in `project_native_race_vehicle_pose` and integration into `src/app/native_race_viewer.cpp`.
