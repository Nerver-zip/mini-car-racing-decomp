---
title: "MCR-10 Vehicle Physics and Attributes Evidence"
summary: "Pinned-binary static reconstruction of vehicle attributes, driver update flow, grip/sliding, and the original skid-mark raster and lifetime path."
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
5. Barrier response (`FUN_00409650`), equipment and projectile dispatch
   (`FUN_004117c0`), object updates and destruction. The CPU reads the
   longitudinal response at `+0x8fc`. [V16](MCR-14-CPU.md#v16-hard-rematch-with-seven-computers)
   observes it across the next launch.
6. Per-driver post-collision finalization (`FUN_0040b460`, `FUN_0040c280`, `FUN_0040c8a0`, `FUN_0044ce00`, `FUN_0040c9f0`).
7. Checkpoint/lap progression (`[edi+0xac8] - [edi+0xac4]`).

**Observed input sampling (`FUN_00447f50` -> `FUN_0040d2b0`):**
- `FUN_00447f50` runs every 6 simulation ticks (`+0x5b5 % 6 == 0`), reads slots `0, 2, 1, 3` via `FUN_0042aa70`, scales `(slot0 - slot2) * 0.01f` and `(slot1 - slot3) * 0.01f`, and passes them to `FUN_0040d2b0(driver, steer, throttle, buttons)`.
- `FUN_0040d2b0` writes `[ecx+0x894]` and `[ecx+0x898]` directly when recovery timer `[ecx+0x878] <= 0`, or applies exponential smoothing with `alpha = [ecx+0x880]` when `[ecx+0x878] > 0`.

The [Versus controller](MCR-14-CPU.md#v10-and-v11-late-hard-grids)
calls the latch on every tick including held requests. The four-tick
refresh controls decision generation. A finish lock at `0x40850d..21`
clears applied inputs even for an inactive car. The destruction handler
at `0x40d380` leaves them intact.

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
  - `0x45c4cc` = `1.3f` (`kSlideYawMultiplier` used in `FUN_00408590` and `FUN_0040bb80`), `0x45c3d8` = `3.14159265f` (pi), `0x45c4f8` = `256.0f`, `0x45cfa8` = `0.02454369f` (`2*pi/256`).
  - `FUN_0040d440` Quick Race / default upgrade multipliers: `0x45c568` = `1.17` (`top_speed * 1.17^level`), `0x45c564` = `0.85f` (`base_accel * 0.85^level`), `0x45c560` = `1.23f` (`tire_level`).
  - Dynamic ground shadow (`FUN_00417830` -> `FUN_004138d0` / `FUN_00417050`): computes 3D vehicle mesh XY bounds and submits a projected quad, composited via RGB565 channel halving.
  - The shadow's `+0x118` projection correction is now statically traced to `(-[+0x2bc] * 0.1f - [+0x11c]) * 2560.0f + 0.5f`, converted by the x87 truncate helper at RVA `0x51f30`; see [MCR-09 vehicle dynamics](MCR-09-VEHICLE-DYNAMICS.md#projection-and-shadow-correction). The field meanings and moving-pose parity remain unverified.
- **Observed drifting front-wheel visual angle (`0x40bba3` and `0x423fe5`):**
  - In `FUN_0040bb80` at VA `0x40bba3`: computes `byte_steer = (int8_t) round((visual_steer / (1.3 * pi)) * 256.0)`.
  - In scene renderer at VA `0x423fe5`: converts `byte_steer` to float angle via `byte_steer * (2 * pi / 256.0)`, which stores into `[ecx+0x284]` (consumed by `FUN_00416470` for front wheel rotation around Z).
  - This imparts an exact amplification factor of `2.0 / 1.3 = 1.53846x` to the visual front wheels during steering and drift relative to the bicycle-model yaw delta.
- **Observed model-derived wheelbase (`0x408b39`):**
  - In `FUN_00408590` at VA `0x408b39`: `flds 0x7d0(%esi); fsubs 0x7cc(%esi); fdivl [esp+0x18]`.
  - Wheelbase is `field_7d0 - field_7cc` from the model's DAT contact anchors rather than a constant scalar. For Model 0 (`Micro`), `wheelbase = 0.1364F` (vs `0.40F` fallback). When populated with stock upgrade levels `(0, 0)`, native simulation achieves 100% grip agreement (0 slide samples) and heading RMSE of `0.0386` rad on `flash2_row0_left_turn`.
- **Implemented:**
  - `include/mcr/simulation/vehicle_attributes.hpp`, `src/simulation/vehicle_attributes.cpp`, `tests/simulation/vehicle_attributes_test.cpp`.
  - `include/mcr/simulation/original_physics.hpp`, `src/simulation/original_physics.cpp` (`OriginalVehicleParameters::from_model_index`, `step_original_vehicle` porting `FUN_00408590`, `FUN_0040a0a0`, `FUN_00409650`, and `FUN_0040b460`, plus `SkidMarkPool` with 5,000-entry O(1) swap-with-last eviction).
  - Wheelbase derived from DAT mesh contact anchors (`field_7d0 - field_7cc`) in `OriginalVehicleContactAnchors::wheelbase` and `step_original_vehicle`.
  - Subtle front-wheel drift amplification (`2.0 / 1.3 = 1.538x`) and 8-bit angular quantization in `src/app/native_race_viewer.cpp`.
  - Multi-course visibility and shadow support in `native_race_viewer.cpp` via `make_native_drive_shadow_source_from_bounds` and `pose_native_drive_shadow`, preserving canonical A1 stationary quad regression.
  - The active A1/model-2/variant-8 drive path uses the captured original four-corner shadow quad with a DAT-derived yaw pivot. Other vehicle/course combinations retain a bounds-centered approximation in `make_native_drive_shadow_source_from_bounds`; moving parity is unverified.
  - `make_native_drive_shadow_source_from_bounds` and the original camera projection helpers in `include/mcr/render/native_drive_scene.hpp` / `src/render/native_drive_scene.cpp`.
  - 3D `pitch`/`roll`/elevation support in `project_native_race_vehicle_pose` and integration into `src/app/native_race_viewer.cpp`.

**Shadow regression check:** The active canonical A1 zero-heading source now
returns the captured vertices from MCR-08/MCR-09. The local asset test runs
those vertices through the A1 visibility mask and preserves the independently
captured 539-pixel footprint and mask hash `0x74a67a716043d250`. The prior
generic path's fixed screen offset had no matching original source-coordinate
derivation and was removed; the fallback now anchors its inferred bounds at the
projected vehicle anchor. This is a stationary canonical regression repair,
not evidence of turning, slope, airborne, or other-model parity. The captured
source corners and the limits of the inferred ground-plane pivot are documented
in [MCR-09 vehicle dynamics](MCR-09-VEHICLE-DYNAMICS.md#projection-and-shadow-correction).
## Original skid raster and persistence path

The following is a static x86 trace of the pinned executable named above; it
does not claim a C++ port or original/native visual match. REA assembly evidence
IDs are included for reinspection.

- `FUN_0040b460` (RVA `0x0b460`; evidence
  `ev_4ef8d2bf263ee7581b9ac9556872f9069b027ef78b75da4617cf400e2eb0abca`)
  checks sliding, `slip > 50`, and the mark-disable byte `[driver+0x888]`.
  On the first qualifying sliding tick it calls `FUN_00424f80` at VA
  `0x40b62d` for each wheel's world and projected endpoint, then sets
  `[driver+0xb30]` at `0x40b63b`. Later qualifying ticks call
  `FUN_00425010` at `0x40b680` with current/previous endpoint arrays, per-wheel
  pattern state, and `[driver+0x7b8]`.
- `FUN_00425010` (RVA `0x25010`; evidence
  `ev_8e4c4fd64800a6a32b65876a4b897d07536c71d787d820b87c39d7ae7e480fb7`)
  skips when renderer flag `[this+0x444]` is zero (VA `0x425016`–`0x42501e`),
  projects the current XYZ endpoint to integer raster coordinates, and calls
  `FUN_00439590` at `0x4250af`.
- `FUN_00439590` (RVA `0x39590`; evidence
  `ev_5f399628445cfdd074e37551494fdec9a41830bd2712196cc09f7e1d3fda640f`)
  connects projected endpoints with a Bresenham-style dominant-axis line. It
  uses signed 16.16 increments with `+0x8000` rounding, clips coordinates to
  `(-32767,32766)`, conditionally calls `FUN_00439850` for nonzero phase, then
  toggles the per-wheel byte once for each in-range step. Out-of-range steps
  skip that toggle. The final stepped coordinate is written back to the
  previous-endpoint state, so later ticks continue the line. Instruction
  ranges `0x439687`–`0x4396a6` and `0x439721`–`0x439754` divide the minor-axis
  delta by the dominant-axis length, add `0x8000` to the starting minor-axis
  coordinate, and choose a signed one-pixel major-axis step. The loops at
  `0x4396b7`–`0x439705` and `0x43975b`–`0x4397a9` visit the starting coordinate
  for each dominant-axis step, then save the terminal endpoint at
  `0x43970b`–`0x439715` or `0x4397af`–`0x4397b8`. Coordinates at or below
  `-32767` and at or above `32766` are skipped (`0x4396bc`–`0x4396dd`,
  `0x439760`–`0x439781`). This is not an endpoint-only mark.
- `FUN_00439850` (RVA `0x39850`; evidence
  `ev_8e8198d4f21e3848ce513d06be2ba6a2d96842a82ffa0bf9c47976c14352ca1e`)
  queries the course row table at owner `+0x9c84`: it selects a run by its
  right endpoint and tests its code against the mode word at `+0x9c90`
  (`0x439885`–`0x4398bf`). The row-pointer indexing selects two adjacent rows
  (`y` and `y+1`), and each row checks two adjacent X positions (`x` and
  `x+1`), producing a four-bit 2×2 mask (`0x4398c8`–`0x4398f9`). If the
  resulting mask is nonzero, it appends an 8-byte record containing raster
  X/Y, mask, and duration. The record fields are at owner offsets `+0x3c`
  (X), `+0x3e` (Y), `+0x40` (lifetime), and `+0x42` (mask), with an 8-byte
  stride (`0x43994a`–`0x43995e`). Its randomized signed-16-bit lifetime uses
  the configured base/spread at owner `+0x9cb8/+0x9cbc` and `FUN_0044fcb0`.
  When the 5,000-entry pool is full, the code at `0x439919`–`0x43993f`
  consumes a random draw `r`, forms `4000*r` (`r*5*5*5*32`), then applies
  signed multiply/add/`SAR 14`/sign correction with magic constant
  `0x80010003`. Exhaustive emulation for every 15-bit draw matches
  `floor(4000*r/32767)`, selecting slots `0..4000`. The native overflow
  selector now ports this transform for a supplied draw.
  `FUN_004392d0` consumes the mask in row-major order: bit 0 is `(x,y)`, bit 1
  is `(x+1,y)`, bit 2 is `(x,y+1)`, and bit 3 is `(x+1,y+1)` (VA
  `0x4393ae`–`0x439419`).
- The raster mode is selected from the current face layer. At VA
  `0x40a239`–`0x40a243`, `FUN_0040a0a0` sign-extends selected face byte `+0x0c`
  into driver `+0x7b8`. At VA `0x40b649`–`0x40b657`, `FUN_0040b460` passes
  whether that field is nonzero; `FUN_00439590` maps false to mode `0x0006`
  and true to `0x0104` at VA `0x4395a1`–`0x4395ae`. The native collision query
  copies the same decoded face layer into `OriginalVehicleState.surface_material`.
- Mask-source setup is partly traced. `FUN_004234f0` (RVA `0x234f0`; evidence
  `ev_7c10233c6a8476d771f619ab487989b2f5758e1171491cff66f00256fa402571`)
  allocates parent workspaces: `+0x44c` points to base `+0x20000`, and
  `+0x750` points to base `+0x28000` (VAs `0x423515`–`0x423525`).
  `FUN_00423600` (RVA `0x23600`; evidence
  `ev_34c9fe449c279e1fc2db7717874add127ccfda23628e81d5bf63fbb5aa38394e`)
  configures the skid renderer through `FUN_00439290` at VAs `0x423772`–
  `0x423778`, passing the span workspace (`parent+0x44c`), row-table address
  (`&parent+0x450`), pixel/workspace pointer (`parent+0x750`), row/pitch
  parameter `0x180`, and row-count address (`&parent+0x754`). These setup
  helpers store the pointers; the table entries are populated later by
  `FUN_0044c0c0` in the course draw/update path.
  `FUN_00439290` (RVA `0x39290`; evidence
  `ev_dfdc2a24c45ba98dd71aefadc90accd7be5247b478199f11b08387d6c7da1b5c`)
  stores the row-table pointer in renderer `+0x9c84` and row-count pointer in
  `+0x9c8c` at VAs `0x439298`/`0x4392a2`.
  `FUN_00439850` indexes it at `0x439885`–`0x43988b` to select a span record.
- `FUN_0044c0c0` (RVA `0x4c0c0`; assembly evidence
  `ev_dd4cf94bbce63f6fe8cfa3ccff7873f5f3de75f81dc7527b1f46180ad340fb7d`,
  pseudocode evidence
  `ev_2f4856444cd53414089e459d5e8f4737aa4c989a0e830c48272797ec948ba40e`)
  fills the row table from selected-course data. `FUN_0044c6f0` loads this
  source from the same payload fields used by the existing visibility decoder:
  word 7 points to the five-word grid descriptor, whose trailing cell bytes
  are loaded at `+0x27b0`; word 5 points to the per-cell span-pointer table at
  `+0x27b4`, word 6 gives its cell count, and `+0x27d4` holds
  `max_tile_x - min_tile_x` as the row stride. This mapping agrees with
  [`ASPHALT-DUELL-VISIBILITY-MAP.md`](../../formats/ASPHALT-DUELL-VISIBILITY-MAP.md).
  In pinned `FUN_0044c6f0` (RVA `0x4c6f0`), the word-5/6/7 inputs are loaded
  at VAs `0x44c73d`/`0x44c744`/`0x44c747`; the grid-byte pointer is stored at
  `0x44c840`, the X-bound difference at `0x44c852`, the span-table pointer at
  `0x44c86c`, and its relative entries are rebased at `0x44c874`–`0x44c88a`.
  For DAT resource 0, the fields are word 5 `0x2ca160`, word 6 `0xf6c` (3,948
  cells), and word 7 `0x2b706c`; the descriptor bounds produce a 141 by 28
  grid. The existing portable payload parser decodes that resource. The
  compositor table is generated from these course-derived row spans, not a
  standalone decal texture. What remains unresolved is which retained table
  contents are live when skid composition runs, and whether its mask and crop
  coverage match the original pixels.
- `FUN_004391f0` (RVA `0x391f0`; evidence
  `ev_603baf305a4fd5822f66a99528cca19350314d5f01826aca9af26528bf6d702b`)
  resets the mark count at owner `+0x9c7c` and initializes mark color from
  `0x202020` through `FUN_004397d0` at `0x43920a`–`0x43922d`; packed surface
  color is stored at `+0x9cb4`. The list caps at 5,000 entries and selects a
  pseudo-random replacement index when full. The native pool test now checks
  the original index transform for a deterministic supplied draw; this does
  not test equality of the original and native RNG streams.
- Its lifetime configuration is more specific than the current inferred
  prototype shows. The function returns with `ret 0xc` and reads the third
  stack argument at `0x439232`. Its sole resolved caller, `FUN_00423600`
  (pseudo evidence
  `ev_b9d09c69da2bc1ab9e7b86c9bcdcdb9da74c1dd9d4009f43e6c4a1e219e62bc1`;
  caller evidence `ev_b62d18769d4893dde71263bb9889d0797d4a522b061c60f811c7496597895a54`),
  loads that value from its setup object `+0x440` at VA `0x4236ca` and pushes
  it at `0x4236d6`. `FUN_004234f0` copies 13 dwords from its caller's setup
  record to object `+0x414` (`0x423502`–`0x423508`); its sole direct call is at
  `0x41ef7d`. That caller writes `0x78` into setup-record dword 11 (`+0x2c`)
  at `0x41ef70`, so the copied value at object `+0x440` is the fixed integer
  120. `FUN_004391f0` converts it with x87 `FILD`, multiplies separate copies
  by `30.0`, `5.0`, and `10.0`, then stores the integer results at owner
  `+0x9cb8`, `+0x9cbc`, and `+0x9cc0`: base 3,600, spread 600, and 1,200.
  `FUN_00451f30` sets x87 rounding to chop before `FISTP`, so these conversions
  truncate toward zero. The per-record lifetime is therefore
  `3600 + floor(600*r/32767)`, where `r` is the 15-bit output of
  `FUN_0044fcb0`, giving 3,600–4,200 ticks. The standalone raster pool begins
  at zero. [Versus](MCR-14-CPU.md#v14-cosmetic-state-and-debris-on-a-crowded-grid)
  also consumes draws from other participants and effect emitters.
- `FUN_0044fcb0` (RVA `0x4fcb0`; pseudo evidence
  `ev_5afe60bc4310d39bc42bff50b6114313805a62d2f0ca1e4bc4ca9c05cf2eb6ea`)
  advances global `DAT_00470c4c` by `state = state*214013 + 0x269ec3` modulo
  2^32 and returns `(state >> 16) & 0x7fff`. PE metadata places this global
  in the zero-filled tail of `.data`: VA `0x470c4c` is offset `0xfc4c` within
  a section with RVA `0x61000`, virtual size `0x11238`, and raw size `0xf000`.
  No other code reference to the global was found, so the loader supplies the
  initial zero state. Ghidra reports ten resolved direct caller functions,
  including skid emission `FUN_0040b460` and per-tick update `FUN_004201b0`
  (caller evidence
  `ev_99e15658fd7aa7d8c28a7e095664346b48d44ec28c3d189417366e2bf19816b3`).
  The standalone pool uses a private stream. The Versus viewer passes
  the shared cosmetic word to the raster pool. Unresolved indirect callers remain outside the Ghidra caller list.
  The new REA records are retained in ignored bundle
  `analysis/raw/mcr10-start-grid/rea-mcr10-skid-pool-rng-20261114.json`
  (SHA-256 `d2ed52beda71270cf81c07ae64eb180ed3f0088b8d361f2ab5b4349aaa67b87b`).
- `FUN_004392d0` (RVA `0x392d0`; entry evidence
  `ev_013a0366226a32f53dc28ed72f699846475851e99ba99f5e894985605bb3f0d2`)
  subtracts elapsed ticks from lifetimes, removes expired records by swapping
  with the last entry, and composites surviving 2×2 masks into the supplied
  raster. Full-lifetime marks use the packed RGB565 color directly when the
  remaining lifetime is at least 1,200 (`0x43939e`–`0x439402`); lower values
  compute `alpha = floor(255 * remaining / 1200)` and blend each destination
  channel toward the configured mark color (`0x439420`–`0x439533`). For the
  observed 16-bit RGB565 setup, `FUN_004391f0` supplies `0x202020` and
  `FUN_004397d0` packs it as `0x2104` (channel setup at `0x4397d0`–`0x43984c`).
  It is called from `FUN_00423c50` at VA `0x423cbb`; construction from
  `FUN_00423600` is at `0x4236e3` (the preceding `0x4236dc` instruction
  prepares ECX).

**Clock input (static-observed):** `FUN_004215c0` reads `[esi+0x16d4]` at VA
`0x42185f` and passes it as the final `FUN_00423c50` argument. The latter
forwards that value to `FUN_004392d0` at `0x423cbb`, where the compositor
subtracts its previously stored value and ages records by the delta. In
`FUN_0041efe0` (RVA `0x1efe0`), `[esi+0x16d4]` is initialized to zero at
`0x41f0a8`, compared with the elapsed-millisecond target count, and advanced
one at a time in the race loop (`0x41f35c`–`0x41f36c`, alternate path
`0x41f84c`–`0x41f862`). The target count is elapsed milliseconds multiplied
by 120 and divided by 1000; the loop calls `FUN_004201b0` once per update
iteration and renders through `FUN_004215c0` when due (see
[MCR-09 vehicle dynamics evidence](MCR-09-VEHICLE-DYNAMICS.md)). This identifies
the compositor input as race-loop update ticks: repeated redraws with an
unchanged counter contribute zero age, while skipped renders accumulate the
intervening tick delta. Native originally aged each record
once per fixed step. That underestimated age for a mark created during a
multi-step frame. The viewer now subtracts the full delta from all marks
when composing the view. See the [Versus frame comparison](MCR-14-RESULTS.md#crash-and-hud-comparison)
for the stride-20 observations. Other stall patterns remain unverified.

The compositor destination and frame order are partly traced. In
`FUN_004215c0` (RVA `0x215c0`; assembly evidence
`ev_dd4720c765b3a9d5bc5c7fa38a24ad506ee260fc0ed6fe6c1a5fdf20939d5e70`,
pseudocode evidence
`ev_c538d36bf43aec0ebd2149eb77327284050b1ec02457c36f3ff3881e28272643`),
the first view pass locks a surface, draws clipped course tile blocks through
`FUN_0044bd80` at VA `0x421718`, then unlocks. A later pass locks a surface,
calls `FUN_00423c50` at `0x421880` (which calls the skid compositor), unlocks
at `0x4218c8`, and presents at `0x42190e`. This establishes that background
redraw precedes skid composition in the same camera update. The intervening
surface selection means backing-buffer identity is not established. The trace
does not show a full-surface clear or prove that every pixel in the skid crop
is overwritten.
Also, `FUN_00423c50` calls `FUN_004392d0` before later current-frame
`FUN_0044c0c0` span-generation calls (first observed at VA `0x423d9d`); which
retained span table is live during skid composition remains unresolved.

When sliding stops or falls below the threshold, `FUN_0040b460` clears
`[driver+0xb30]`, so a later slide seeds a new segment instead of connecting
across the gap.

**Dash-byte clipping (static-observed):** In pinned `AsphaltDuell.exe`
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
`FUN_00439590` (RVA `0x39590`) gates both dominant-axis loops on strict
`-0x7fff < x,y < 0x7ffe` bounds. The out-of-range branches skip the phase-byte
XOR at VAs `0x4396f5` and `0x439799`; an in-range sample toggles exactly once,
even if the byte was zero or the visibility mask rejects every pixel. The
caller `FUN_0040b460` passes the four bytes beginning at driver `+0xb31`, one
per wheel, to `FUN_00425010`, which forwards the selected byte to the line
rasterizer. The same byte sequence is initialized by `FUN_00407ce0` (RVA
`0x7ce0`): it clears `EBX` at `0x407cf8`, then writes `BL` to `[driver+0xb30]`
at `0x40800e` and the zero dword `EBX` to `[driver+0xb31]` at `0x408014`,
covering all four per-wheel phase bytes. The race setup loop in `FUN_00421f10`
(RVA `0x21f10`) calls this initializer at `0x4220bb` after placing the first
driver-row address (`coordinator+0x234b8`) in `EDI`/`ECX` (`0x4220a8`,
`0x4220b9`); it advances by the `0xbb8` driver-row stride at `0x4220ca`.
Therefore the original per-wheel initial phase is zero for each initialized
driver row. The first qualifying skid call only seeds projected endpoints;
subsequent line rasterization begins from that zero phase. This corrects both
the prior clipped-sample phase advance and native `dash_on` seeding. The
clipping evidence bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-skid-clipping-phase-20261114.json`
(SHA-256 `bb602a746e18163f1d67342adb70ba357f1465be8b59ed8716a107e4931fb726`,
`FUN_00439590` Evidence `ev_5438672bc3ebabb01a609f5f8f2469eed1dafccc898302fb20c22f282c892f91`). The setup evidence bundle is
`analysis/raw/mcr10-start-grid/rea-mcr10-skid-phase-init-20261114.json`
(SHA-256 `261ea9eb0b2bc1b4d8535fa3d39bbce8cd48c0168743f9e48cabff7a16139d2d`,
`FUN_00407ce0` Evidence `ev_d36ee04d04107e207b7a2838c649bce2f96db684fafa54f6a45364e1c633a66a`,
`FUN_00421f10` Evidence `ev_0ec476b56224f5d8c6d19da2b0bcddda0ca3bcac4f997c59673eea8f837b07a3`).

**Current C++ boundary:** `rasterize_native_skid_line` ports the dominant-axis
walk, signed 16.16 minor increment, half-unit start bias, coordinate clipping,
per-sample toggle for coordinates inside the original signed range, and
four-bit 2×2 visibility query. Clipped samples now preserve phase; every
in-range sample toggles even when phase is off or the mask rejects it. It
captures each line's emission tick and surface material, and the drive loop
calls the renderer's skid-ingest hook after each fixed step. This keeps
per-wheel phase updates and record insertion independent of display-frame
batching. The active viewer now initializes each cached wheel phase to zero,
matching `FUN_00407ce0`; it no longer seeds the rasterizer from native
`dash_on`. `SkidMarkPool` also copies each emission into a drainable event queue
before its replay-visible 5,000-line history can replace entries; the v1 replay
digest excludes this renderer queue and is unchanged.

`NativeSkidRasterPool` now stores masked raster records rather than assigning
visual persistence to whole lines. It caps at 5,000 records, applies the
observed replacement-index transform before drawing each new record's
`3600 + floor(600*r/32767)` lifetime, ages records once per fixed step, and
swap-removes records only after their lifetime becomes negative. The native
renderer composites full records as RGB565 `0x2104` and ports the observed
1,200-tick fade arithmetic. Focused tests cover the initial LCG output,
replacement/lifetime draw order, per-record expiry, camera-relative 2×2 masks,
and representative full/fading colors. Renderer pool state remains outside
the simulation replay digest; deterministic native playback reconstructs it
through the per-step hook. There is no headless app-loop integration test yet
that exercises multi-step frame batching together with reset and course
replacement.

These checks do not establish the original visual result. The renderer-side
LCG starts at zero but does not account for other consumers of shared
`DAT_00470c4c`; the separate replay-visible line-history pool still has a
private replacement stream, a 5,000-line cap, and 2,400-tick source-segment
lifetime. Its pending event queue is drained per step and is not used as the
renderer's persistence store.
The live retained span table at composition time, backing-buffer identity,
full target-surface coverage, wheel-contact geometry, shared RNG ordering, and
synchronized original/native mark paths remain unresolved. Complete skid
raster fidelity remains **FAIL**; original/native visual comparison remains
**UNVERIFIED**.

**Phase initialization and clipping correction verification (2026-11-14):**
Focused native regressions check zero initial phase, a line crossing the
negative signed bound, a line whose only sampled point is out of range, and an
in-range sample rejected by every visibility cell. From the repository root:

```sh
cmake --build --preset dev --target mcr_vehicle_render_data_tests -j2
ctest --test-dir build/dev -R '^vehicle-render-data$' --output-on-failure
```

Both commands passed; CTest reported `vehicle-render-data` 1/1. The zero seed
and clipped-sample toggle now match the cited static x86 initialization and
branch behavior. Original/native skid visual output remains unverified.

## 2026-11-18 cross-course differential batch (original vs native)

Seven isolated-Wine captures compared with `mcr_qa_harness.py compare` (cached
originals under ignored `analysis/raw/qa-harness/batch-*`), 240-360 ticks each:
c3/m5 straight, c9/m0 left turn, c14/m6 chicane, c19/m3 straight, c24/m7 left
turn, c29/m4 chicane, c33/m1 straight. Five matched immediately; two exposed
the telemetry sign of `+0x730` and one exposed airborne-dynamics errors.

Observed and fixed:

- **Signed speed.** `+0x730` is stored signed on the full-grip branch
  (`FUN_00408590` `0x408ecc`) and unsigned on the sliding branch. Native
  `speed` stays a magnitude; `OriginalVehicleState::speed_negative` (not in the
  digest) records the sign and the diagnostic CSV emits it.
- **Airborne steering.** Native zeroed steering and skipped the sliding-branch
  yaw update while airborne. The original does neither: the only gate in the
  `0x408982..0x40913e` path is the ground-contact byte `+0x7a5`, which zeroes
  the smoothed throttle (`+0x898`, `0x409142`). On course 24 / model 7 the car
  leaves the ground by 0.0015 on a slope and keeps steering; yaw, z, pitch
  and speed now match the original through the 14-tick hop (z within 1e-4).
- Native airborne throttle scaling (`0.1 / speed`) was replaced by zero
  throttle drive, per `0x409142`.

Still open in the same capture: after the landing at tick 198 the original
loses speed in steps (planar velocity drops at ticks 198, 202-205, apparent
repeated wall contacts) and native diverges from tick ~200 (speed 1.78 vs
1.66 at tick 202). The landing velocity formula, the airborne lateral-grip
threshold (`max_lat_accel * 0.1`, not located in the original) and the
second wall contacts are unresolved.

Booster/oil state fields (observed in `FUN_00408590` `0x408629..0x4086ed`):
`+0x874` counts down while adding `+0x870 * forward / 120` to planar velocity
(a timed boost; `FUN_0040b3xx` sets `+0x870 = 4.0f`), and `+0xa54` counts down
while adding `(+0xa48, +0xa4c) / 120`; `+0x888` replaces steering with the
spin direction `+0x88c` and scales throttle (`0x408803..0x408866`). Their
triggers are not yet traced.

### Landing divergence detail (course 24 / model 7, left_turn; unresolved)

Aligned records 196-209: both runs land at tick 198 (contact 1, pitch -0.110
identical). From 199 native applies sliding lateral friction at full strength
(speed 1.8115 -> 1.794 -> 1.7835 -> 1.7238 -> 1.6645, about -0.06 per tick from
201) while the original speed rises to 1.8194 at 199, creeps down by about
0.0075 per tick until 202, and only reaches the same -0.06 per tick slope at
203-204. The late slope is identical, so the lateral-friction mechanism is
right and its onset after a landing is wrong by about four ticks. Candidates
(none confirmed): a post-landing grace counter; the byte at `+0x8b0`, which the
QA record shows cycling through -37/0 and is therefore not the boolean native
treats as `wall_drag_active`; `+0xa00`, cleared at `0x408eb0`. The original
`recovery_timer` (`+0x878`) stays 0 here, so it is not the grace mechanism.

### Landing velocity formula (fixed, verified on the course 24 hop)

`FUN_0040a0a0` `0x40a385..0x40a506` transforms the velocity at touchdown using
the angle `ang = -((v . (cos az, sin az)) / |v|) * slope_magnitude` (`|v| = 1`
when zero; `az`/magnitude are the landing face's `+0x14` / `+0x18` stored at
`+0x8b0` / `+0x8ac`), then `A = vz sin + |v| cos`, `B = (vz cos - |v| sin) / -3`,
horizontal speed `(A cos - B sin + |v|) / 2`, `vz = A sin + B cos`. Native used
the car's pre-landing pitch instead. With the original formula the landing tick
(198) and the next tick's lateral velocity agree with the capture to 4 digits.
The longitudinal difference of about 0.04 that appears one tick later (tick
199: original -1.5219, native -1.4788) is still unexplained; the previous
"friction onset" note above is superseded: `+0x8ac/+0x8b0` are floats (slope
magnitude/azimuth), so the QA `sliding` field is a misread of those bits.

## Vehicle attribute dataflow (GOAL.md section 4), verified on all eight models

Native chain: DAT/attribute row -> `OriginalVehicleParameters::from_model_index`
(Time Trial upgrade setting engine +2, tires +2, armor +0) -> `step_original_vehicle`.
Runtime consumers, each checked against original captures
(`analysis/raw/qa-harness/batch-*`, isolated Wine, models 0..7):

| Attribute | Runtime field | Consumer | Evidence |
| --- | --- | --- | --- |
| Speed (drive power) | `top_speed = row * 1.17^2` | forward drive `dv = (throttle * top_speed + slope) / 120`; `nominal_speed` (400-tick simulation * 1.05) feeds the steering attenuation and the collision-damage divisor | Straight launches on models 5, 3, 1 and turns on 0, 7, 4, 6 match pose/speed to <= 1e-5 |
| Acceleration | `base_accel * 0.85^2 * 1.23^2` | becomes `max_lat_accel`, the grip/slide threshold (lateral dv per tick) | all of the above (grip changes land on the same ticks) |
| Traction | surface `traction_factor` * `max_lat_accel` | `lat_threshold` and lateral friction | off-road factors checked in `original_physics_test`; original off-road capture still missing |
| Armor | `max_health = (armor_units + armor_upgrade) * 20` | health `+0x908` reset value (`FUN_0040ab00`), collision damage target | runtime `max_health` equals native for all eight models: 60, 60, 80, 100, 100, 80, 80, 80 (rows 0..7) |
| Drag / rolling | `k_drag`, `k_roll` | cubic drag `FUN_00408590` `0x408c28` | same captures |
| Steering | `steer_sensitivity` | `delta`, with speed attenuation `0.5..1.2` | same captures |
| Model geometry | DAT bounds | `+0x7e0/+0x7e4` barrier ellipse, `+0x80c` start offset, probe extent | wall-hit captures (rows 2 and 7) |

Limits: only the Quick Race / Time Trial upgrade setting (+0/+2/+2) was captured;
upgrade levels 0-5 for every row, a UI-bar-to-physics comparison, and the
meaning of "traction" as a selection-screen stat versus `max_lat_accel` are
UNVERIFIED. No armor-dependent damage reduction was found: damage depends on
speed, impact angle and `nominal_speed`, while armor only scales total health.

### Post-touchdown throttle (course 24 / model 7): whole capture now pose-matches

Debug output showed the native contact state toggling airborne/landing/on-ground
exactly like the original's on-ground bit (198 on, 199-200 off, 201+ on), so the
contact criteria are right. The step that starts with contact = landing (1) was
still applying full throttle (`+7.1 / 120` per tick for model 7) plus rolling
resistance, while the original does not. Zeroing the throttle drive for
`landing` as for `airborne` (`0x409142` zeroes `+0x898` when `+0x7a5 == 0`)
makes the whole 360-tick capture (hop, landing, wall contacts) match within
tolerance (`raw_pos_dist` peak 0.019). All nine cached captures (course 0 wall
hit, courses 3, 9, 11, 14, 19, 24, 29, 33) still match on pose. Residual: a
constant speed offset of about 0.037 and grip regained one tick late (native
tick 222 vs original 221), so the exact original condition (probably the
contact byte read at a different point of the tick) is not located. The earlier
"longitudinal gap" note is resolved by this change.

## Off-road slowdown (GOAL.md section 5): verified on course 8, model 2

A native-only sweep (35 courses x steer-left/steer-right, 720 ticks) found
off-road contact only on course 8 (left, from tick 179) and course 23. An
original capture of course 8 (`probe_l`: 90 ticks throttle, then throttle+left
to tick 720; ignored output `analysis/raw/qa-harness/offroad-c8/`) showed:

- Entry at tick 178 matches the native face/surface flag (`face flags & 1`) and
  the first off-road tick's speed to 1e-5.
- The original deceleration grows within each 6-tick cycle (-0.0091, -0.0111,
  -0.0127, -0.0138, -0.0147, -0.0154, then back to -0.0093) and resets at the
  input latch; native applied the factor once per tick without compounding.
- Cause: `FUN_00408590` `0x40861b` stores `+0x898 = +0x898 * throttle_factor`
  back every tick, so the latched throttle decays by `0.8^k` until the next
  latch. Native now stores the scaled value too.
- Result: the whole 720-tick run (about 540 off-road ticks, wall contacts,
  spin-outs) matches within 1e-5 on position, speed and yaw. Surface table
  values `(0.8, 0.5, 2.0)` for off-road 1 are confirmed by this capture.

Not verified: the second off-road class (`flags & 2`), themes 1 and 9, the
water/snow tables, and re-entry/destruction rules for invalid areas. A second capture, course 23 (right, ~327 off-road
ticks from tick 160, model 2), also matches within 1e-5 over 720 ticks.

## Face flag `2` census and its (absent) surface effect

`mcr_hazard_planner DAT COURSE 2 96` (with `PLANNER_FACES=2` for centroids) counts face flag values.
Flag `2` faces exist on 10 of the 35 courses (0, 1, 6, 11, 14, 15, 16, 23, 30, 33; 4-14 faces each);
flag `1` (off-road class 1) on most others. On course 0 the flag-2 faces are two thin strips
(y 0.08..0.42, x 2.0..4.5 and -4.5..-2.2) at the figure-eight crossing. The planner-routed one-lap
original capture (`lap-c0`) reports a ground face in that id set for 946 of its 3468 ticks, and
native, which selects the surface table from `flags & 1` only, matches it to 8e-7 over the whole
run. Observed: flag-2 faces cause no slowdown or traction change on course 0 (a road course); the
surface selector `+0x7c8` is written only by constant stores in the disassembly (`0x40801a`,
`0x40a658`, `0x40a666`), so the 3-entry table's third row has no observed trigger. Inferred: flag 2
marks the crossing/layer transition rather than an off-road class; not verified on the other nine
courses or on themes 1 and 9 (snow/water tables), whose off-road class-1 values are unmeasured.

## 2026-11-18 drift smoke (GOAL.md section 9): trigger, pool, and render trace

Pinned `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. REA
assembly/pseudocode evidence; no synchronized original smoke frame was
captured (the QA frames are pre-HUD 640x460 and the effect is small).

### Trigger (FUN_0040b460 0x40b5a1..0x40b624)

While the driver is active, grounded (`+0x7a5 != 0`), sliding (`+0x8b4 == 0`)
and not suppressed, `+0xa00 > 30` (the skid marks need `> 50`) emits one puff
per wheel. An off-road selected face (`+0xa15 & 1`) arms the suppression
counter `+0xa08 = (120 * 0x3c) / 100 = 45` and resets `+0xb30`; while armed
the suppressed branch (kinds 2/4/5 keyed by the untraced `+0xa10`) runs and
kind-1 drift smoke is skipped.

### Pool (FUN_00413060, FUN_00413220, FUN_00413320)

- 80 sub-objects of 0x13c bytes (4 wheels x 20 driver slots); each wheel
  pool holds 12 slots of 0x18 bytes: 3 position floats, lifetime short at
  +0x0c, id at +0x0e, layer byte at +0x10, direction bytes at +0x11/+0x12
  (from `FUN_0040b870`: the unit planar velocity), kind at +0x16.
- The per-wheel ring cursor advances ONLY when the shared owner gate
  `+0x62d4` (cycled 2,1,0 by the per-tick aging) is zero: one slot per wheel
  every 3rd qualifying tick. Kind-1 lifetime `(50 * 24) / 100 = 12`.
- `FUN_00413220` (called from `FUN_004201b0` once per tick, before the
  emission loop) decrements every lifetime; flagged sub-objects add
  `0.3 / [+0x62c8]` to the slot Z each tick (the rise-flag writer was not
  located); it also tracks the alive average position.

### Render (FUN_00424c70 -> FUN_00439c90 -> FUN_0043a7d0/FUN_0043a090)

The scene render's type-2 pass (`FUN_00423c50` 0x423c.., list head
`+0x1ac08`) passes the pool to `FUN_00424c70`/`FUN_00413320`, collects the
alive slots and rasterizes one quad per puff:

- Size grows with age: `(0x18 - lifetime) * 0.0416666 * scale[kind]`, with
  kind-1 scale `0.03` from the `FUN_00439b20` configuration table (kind 0:
  0.06, kinds 2/4/5: ~0.049).
- Alpha fades with age: `lifetime * 0xff / 0x18` (127 at spawn, 0 at expiry).
- The quad endpoints are the position offset by the direction bytes times
  the grown size (`byte * size * 0.007874016`), so the puff elongates along
  the car's motion axis.
- Kind-1 per-vertex colors are `0xFFFFFF` and `0xB0C0FF` blended through
  the gouraud ramp at `0x46484c` with per-pixel interpolated attributes;
  the rasterizer shares the course span table (`FUN_0044c0c0`) used by the
  skid compositor.

### Native implementation and its limits

`OriginalSmokePool` (`include/mcr/simulation/original_physics.hpp`) ports
the ring, the 3-tick gate, the 12-tick lifetime, the per-wheel anchor
positions, the layer byte and the direction; `step_original_vehicle` gates
it on the real slip state (`kOriginalDriftSmokeSlipThreshold = 30`) with the
45-tick off-road suppression. The viewer projects the alive puffs and blends
a soft disk toward light gray with the original age-grown size and
age-faded alpha (`composite_native_drift_smoke_rgb565`). The skid marks are
untouched. Classification: **Partially verified** — the emission model is
x86-traced and regression-tested, but the render is a visual approximation
(no original smoke frame was captured for pixel comparison), the gouraud
`0x46484c` blend is not bit-matched, and the suppressed off-road dust kinds
(2/4/5, keyed by `+0xa10`) and the rise flag remain untraced.
