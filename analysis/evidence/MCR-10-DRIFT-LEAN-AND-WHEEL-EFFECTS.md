---
title: "MCR-10 Drift Inclination and Wheel-Region Effects Evidence"
summary: "Phase A frame-diff classification and x86 recovery for course-3 drift inclination (CSV alignment vs FUN_0040b9c0 body drift roll and Branch B lat_accel), the 0x45c61c wheel-anchor/skid recenter scale, FUN_0040b460 72-tick off-road dust, FUN_004399a0..FUN_0043aa10 / 0x46484c smoke/dust ribbon composition, and FUN_00423c50 pass ordering."
category: evidence
status: current
tags:
  - mcr-10
  - rendering
  - vehicle-physics
  - smoke-dust
  - drift
  - off-road
---

# MCR-10 drift inclination and wheel-region effects evidence

- Investigation date: 2026-11-19.
- Canonical executable: `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` (image base
  `0x00400000`, RVA = VA − `0x00400000`).
- Canonical DAT: `datfile.dat` SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Scenario fixtures (tracked):
  - [c3_drift_lean.json](../qa_harness/scenarios/c3_drift_lean.json) (course 3,
    model 7, variant 8, 1,134 ticks, 24 captured frames).
  - [c8_offroad_dust.json](../qa_harness/scenarios/c8_offroad_dust.json) (course 8,
    model 2, variant 8, 1,737 ticks, 18 captured frames).
- Evidence discipline: every claim below is labeled **observed** (disassembly,
  binary bytes, CSV telemetry, or rendered frame pixels), **inferred**, or
  **unverified**.

## Phase A — Frame diff and telemetry classification

Before changing code, baseline `compare/` captures (`c3-drift-lean`,
`c8-offroad-dust`) were inspected across the target drift and off-road windows.

### Finding 1 — Tick-1043 `pitch`/`roll` timing vs body drift roll (**observed**)

1. **Telemetry CSV index offset (**observed**):** In `mcr_qa_harness.py`,
   original telemetry logs `sim_tick_index` starting at `0` for the first
   step, whereas native diagnostic CSV logs `tick` after the step starting at
   `1`. Comparing unaligned row indices pairs `orig[1043]` against
   `native[1043]` (which is sim tick `1042`). When properly aligned
   (`orig[t]` vs `native[t + 1]`), physics `pitch` and `roll` already match
   at tick `1043` and across all `1,134` ticks within `5.18e-7 rad` — there
   was no physics update-order lag.
2. **Missing visual body roll (**observed**):** Even with matching physics
   `pitch`/`roll`, the baseline native car remained upright at `c3` ticks
   `420` (`pitch=0`, `roll=0`, sliding turn) and `1043..1060` (opposite lean
   angle in screen space), because `native_race_viewer.cpp` projected only
   `state.roll` and lacked `FUN_0040b9c0`'s additive lateral-acceleration body
   lean (and Branch B of `FUN_00408590` stored unsigned `abs(slip)/4` into
   `+0xb88`).

Aligned `c3-drift-lean` physics `pitch` and `roll` around tick `1043`:

| `orig` tick | `native` tick | Original (`pitch`, `roll`) | Native (`pitch`, `roll`) | `|dpitch|` | `|droll|` |
| ---: | ---: | --- | --- | ---: | ---: |
| 1038 | 1039 | `(+0.000000, +0.000000)` | `(-0.000000, -0.000000)` | `0.00e+00` | `0.00e+00` |
| 1039 | 1040 | `(+0.000000, +0.000000)` | `(-0.000000, -0.000000)` | `0.00e+00` | `0.00e+00` |
| 1040 | 1041 | `(+0.000000, +0.000000)` | `(-0.000000, -0.000000)` | `0.00e+00` | `0.00e+00` |
| 1041 | 1042 | `(+0.000000, +0.000000)` | `(-0.000000, -0.000000)` | `0.00e+00` | `0.00e+00` |
| 1042 | 1043 | `(+0.000000, +0.000000)` | `(-0.000000, -0.000000)` | `0.00e+00` | `0.00e+00` |
| **1043** | **1044** | **`(-0.056810, -0.317779)`** | **`(-0.056810, -0.317779)`** | `1.72e-08` | `1.54e-07` |
| 1044 | 1045 | `(-0.062207, -0.316397)` | `(-0.062207, -0.316397)` | `1.53e-08` | `3.09e-07` |
| 1045 | 1046 | `(-0.067581, -0.315329)` | `(-0.067581, -0.315329)` | `7.18e-09` | `1.53e-08` |
| 1046 | 1047 | `(-0.072857, -0.314186)` | `(-0.072857, -0.314186)` | `8.20e-09` | `8.26e-08` |
| 1047 | 1048 | `(-0.078031, -0.312973)` | `(-0.078031, -0.312973)` | `4.31e-08` | `4.10e-07` |
| 1048 | 1049 | `(-0.083105, -0.311695)` | `(-0.083105, -0.311695)` | `7.24e-08` | `4.86e-07` |
| 1049 | 1050 | `(-0.088076, -0.310356)` | `(-0.088076, -0.310356)` | `6.48e-08` | `1.40e-07` |
| 1050 | 1051 | `(-0.092945, -0.308959)` | `(-0.092945, -0.308959)` | `3.07e-08` | `2.75e-07` |

Whole-run aligned extrema (`0..1133`): `max |dpitch| = 4.972e-07 rad`,
`max |droll| = 5.177e-07 rad`.

### Finding 2 — Wheel-region diff classification (**observed**)

Visual inspection of zoomed triptychs revealed **four distinct causes** in
baseline `compare/` frames (do not conflate skid geometry with smoke/dust):

| Frame (`capture:tick`) | Baseline car-box `>24` / `>60` px | Dominant diff categories observed before fixes |
| --- | ---: | --- |
| `c3:420` | 1,312 / 541 | **(a)** Missing body drift lean (car upright vs tilted); **(b)** 4–7 px longitudinal shift on skid tracks (`0.000390625F` recenter bug -> fixed wheels/skids); **(c)** soft gray placeholder disk vs subtle blue-tinted kind-1 smoke trail; **(d)** wheel-spoke rotation. |
| `c3:500` | 1,143 / 409 | **(a)** Drift lean delta on body/fenders; **(b)** shifted skid tracks behind rear & front tires; **(c)** kind-1 smoke ribbon shape/color (`0xC0C0FF` vs gray disk); **(d)** wheel spokes. |
| `c3:1042` | MAE `0.94` | **(a)** Drift lean + car edge shift; **(b)** long dual skid tracks shifted ~6 px longitudinally; **(c)** bluish drift smoke ribbon. |
| `c3:1043` | 1,670 / 656 | **(a)** Compounded physics roll (`-0.318 rad`) + missing body drift lean; **(b)** shifted skid tracks; **(c)** kind-1 bluish smoke ribbons from rear/side wheels; **(d)** wheel spokes. |
| `c3:1044` | 1,708 / 644 | Same four categories as `1043` with peak lean and twin wheel smoke/skid trails. |
| `c3:1050` | MAE `0.98` | Same as `1043/1044`. |
| `c3:1060` | 1,662 / 697 | **(a)** Body lean & shadow alignment; **(b)** twin skid tracks; **(c)** trailing kind-1 smoke ribbons; **(d)** wheel spokes. |
| `c8:529` | 672 / 274 | **(a)** Missing drift lean while sliding off-road edge; **(b)** shifted skid entry tracks; **(c)** missing off-road tan dust (`kind 2`) during 72-tick cooldown; **(d)** wheel spokes. |
| `c8:560` | 1,103 / 611 | **(b)** Shifted rear/front skid entry tracks; **(c)** missing tan gravel dust plume (`kind 2`, `0xC8AA60`) trailing up-left behind wheels (intermediate fix before pass-order correction also showed solid tan dust over the dark windshield); **(d)** wheel spokes `(323,243)`/`(325,243)`. |
| `c8:1295` | 1,431 / 776 | **(a)** Subtle body roll in turn; **(b)** shifted curb/gravel skid tracks; **(c)** missing tan dust streak behind rear wheel; **(d)** wheel spokes. |
| `c8:1320` | MAE `1.09` | Same categories as `c8:1295`. |
| `c8:1530` | 1,085 / 434 | **(c)** Peak missing tan dust fan under/behind rear wheels & body edge; **(b)** shifted skid marks; **(d)** wheel spokes. |

## Phase B — Binary-recovered x86 rules (**observed**)

All addresses are VA in `AsphaltDuell.exe` (`75df2508...`). Constants were read
from `.rdata` (`0x5c000` file offset) and `.data` (`0x61000` file offset).

| Function / Data (RVA) | Key instructions & constants (**observed**) | Recovered rule & C++ site |
| --- | --- | --- |
| `FUN_00408230` (`0x8230`), `.rdata 0x45c61c` | `0x4082e4..0x408374` builds 4 local anchors from `+0x7cc..+0x7dc` scaled by `.rdata 0x45c61c = 0.00390625f` (`1/256`, `0x3b800000`, previously mistyped as `0.000390625f` in native recenter); `0x4082cc..0x4082df` pushes `0.7f` (`0x3f333333`) scale; `0x408375..0x4083d7` transforms by `Rz(yaw)*Ry(-pitch)*Rx(roll)`. | Fixes the 4–7 px longitudinal wheel-anchor & skid-mark shift in `original_model_contact_anchors` (`src/simulation/original_physics.cpp`). |
| `FUN_00408590` Branch B (`0x92cf..0x92f9`) | `0x4092e3..0x4092e9`: `fabs` -> `+0xa00` (`slip_ratio`); `0x4092ef..0x4092f9`: `fld [esp+0x30]`, `fdiv ds:0x45c400` (`4.0`), `fstp [esi+0xb88]` (**signed** `lat_accel`, NOT `fabs`). | Restores signed `state.lat_accel = signed_slip / 4.0` in Branch B (`src/simulation/original_physics.cpp`) while keeping unsigned `slip_ratio`. |
| `FUN_0040b9c0` (`0xb9c0`) | `0x40b9d2..0x40b9f3`: `lean = [esi+0xb88] / -300.0f` (`0x45c510 = -300.0f`), zeroed if spin byte `[esi+0x888] != 0`; `0x40ba9e..0x40bad9`: clamped to `[-0.3f, 0.3f]` (`0xbe99999a`, `0x3e99999a`); `0x40bb65..0x40bb82`: added ONLY to body roll `[edi+0x1c]` (`fadd [esi+0x788]`), NOT shadow roll `[edi+0x26]` (`0x40bc39`). | `original_vehicle_visual_drift_roll` in `original_physics.cpp`, applied only to vehicle body projection (`native_race_viewer.cpp`). |
| `FUN_0040b460` (`0xb460`) | `0x40b46e..0x40b4ac`: `ebp = ([esi+0x8b8] * 12) * 10 / 200 = 72` ticks (`120` Hz * 0.6s); `0x40b474..0x40b4c7`: stack theme table `{2, 4, 2, 2, 2, 2, 2, 2, 2, 5}` indexed by `[esi+0xa10]` (`world.course_theme()`); `0x40b4dc..0x40b4eb`: off-road flag `[esi+0xa15] & 1` arms `+0xa08 = 72` and resets `+0xb30 = 0`; `0x40b4f2..0x40b56e`: while `+0xa08 > 0`, decrements `+0xa08`, computes `life_pct = (+0xa08 * 100) / 72`, emits 4 wheels with `dust_kind`, and `jmp 0x40b6a5` (skips drift smoke & skid marks). | `kOriginalOffroadSmokeSuppressTicks = 72`, `original_offroad_dust_kind_for_theme`, `original_smoke_initial_lifetime`, and `step_original_vehicle` emission (`src/simulation/original_physics.cpp`). |
| `FUN_00412f50` / `FUN_00413060` / `FUN_00413220` / `FUN_00413320` (`0x12f50..0x13374`) | `0x412fb4` init sets shared gate `+0x62d4 = 2`; `FUN_00420618` calls `FUN_00413220` once per tick before `FUN_0040b460` (`0x420653`), cycling gate `2->1->0` and decrementing all 12 slot lifetimes (optional `bit 0x10` z-rise); `FUN_00413060` advances ring cursor mod 12 only when `gate == 0` (`life = (scale * 24) / 100`, default `{100,50,70,50,70,70}`); `FUN_00413320` walks newest-to-oldest stopping at `lifetime < 0`. | `OriginalSmokePool` (`src/simulation/original_physics.cpp`), wired into `run_native_original_drive_loop` & `update_original_scene`. |
| `FUN_00423c50` (`0x23c50`) | `0x423cbb` skids -> `0x423cc0..0x423ec5` ground shadows (`+0x1ac04` type-0) -> `0x424093..0x42410a` smoke/dust (`+0x1ac08`) -> `0x42410a..0x4244de` vehicle bodies (`+0x1ac04` case 0 -> `0x4241b5`) -> bridges/overpasses. | Moving `composite_native_smoke_ribbons_rgb565` in `NativeRenderer::Impl::draw_scanline_preview` (`src/render/native_renderer.cpp`) immediately after `apply_native_ground_shadow_rgb565` and before `resolve_native_2x1_rgb16` eliminated windshield/hood overdraw. |
| `FUN_004399a0` (`0x399a0`) | `0x439a32..0x439aac`: quad UV grid `(1,5),(1,252),(31,252),(31,5)`; `0x439ac5..0x439b16`: 256×32 alpha LUT `clamp((0x84 - |col*8 - 128|) << 2, 0, 255) * a >> 8`. | `build_native_smoke_alpha_lut` and vertex UVs (`src/render/native_visibility_runs.cpp`). |
| `FUN_00439b20` (`0x39b20`) & `FUN_0043aa10` (`0x3aa10`) | `0x439b71..0x439ba0`: half-width scales `{0.06, 0.03, 0.048, 0.012, 0.048, 0.048}`; `0x439b51..0x439bb8`: RGB colors `0xFFFFFF`, `0xC0C0FF`, `0xC8AA60`, `0xFFFFFF`, `0xB0C0FF`, `0x000000`; `0x43aa10..0x43ab03`: lit & `rgb/3` shadowed RGB565 components. | `native_smoke_kind_scale` & `native_smoke_kind_rgb565_components` (`src/render/native_visibility_runs.cpp`). |
| `FUN_0043a7d0` (`0x3a7d0`), `FUN_00439d10` (`0x39d10`), `FUN_00439eb0` (`0x39eb0`) | `0x43a800..0x43a896`: half-width `(24 - life)/24 * scale[kind]`, `ox = -dir_y_i8/127 * hw`, `oy = +dir_x_i8/127 * hw`; `0x43a901..0x43a9af`: vertex `alpha = life * 255 / 24`, `u = (seq << 8) / 20`; `0x43a9e3..0x43a9fa`: taper `quads.front().alpha0 = 0`, `quads.back().alpha1 = 0`; `0x439d10` projects to 16.16 screen coords; `0x439eb0` queries `FUN_0044c0c0` visibility runs. | `build_native_smoke_ribbon_quads` (`src/render/native_visibility_runs.cpp`) & caller in `src/app/native_race_viewer.cpp`. |
| `FUN_0043a090` (`0x3a090`) & `.data 0x46484c` | `0x43a4d1..0x43a510`: layer visibility mask `layer == 0 ? 0x6 : 0x4`, shadowed on span bit `0x1`; `0x43a55f..0x43a5ba`: `t = (u_along >> 8) & 0xff`, `col = clamp(v_across >> 8, 0, 31)`, `noise_row = ((u0*(255-t) + u1*t) >> 8) & 0xff`, `alpha_row = (a0*(255-t) + a1*t) >> 8`, `mix = (noise[noise_row*32+col] * alpha_lut[alpha_row*32+col]) >> 7`; `0x43a5c5..0x43a66c`: RGB565 blend `(d*(255-mix) + src*mix) >> 8` (saturates to `src` for `mix > 255`). | `composite_native_smoke_ribbons_rgb565` & SHA-256-verified `load_pinned_smoke_noise_table` (`src/render/pinned_wheel_texture.cpp`, `.data VA 0x46484c` = file offset `411724`, 8,192 bytes, `min=0, max=255, mean=123.58`). |

## Before / after comparison results (**observed**)

### World-state differential parity

Both official `mcr_qa_harness.py compare` runs still report **MATCH** with
`first_raw_divergence: null` across all ticks:

| Capture | Aligned ticks | `max_abs.raw_pos_dist` | `max_abs.rel_pos_dist` | `max_abs.speed_diff` | `max_abs.yaw_diff_rad` |
| --- | ---: | ---: | ---: | ---: | ---: |
| `c3-drift-lean` | 1,134 | `7.043e-06` (tick 678) | `1.142e-05` (tick 678) | `5.106e-06` (tick 399) | `4.974e-06` (tick 871) |
| `c8-offroad-dust` | 1,737 | `6.917e-06` (tick 1366) | `8.486e-06` (tick 839) | `5.020e-06` (tick 308) | `6.007e-06` (tick 1524) |

### Frame comparison metrics (`compare/` -> `recheck/`)

Metrics across the 640×460 pre-HUD frames (`dark-body IoU` = IoU of pixels
`max(R,G,B) < 38` inside `[280..360, 200..255]`; `car_gt24` / `car_gt60` = max
channel diff count inside `[240..390, 185..285]`):

- **`c3-drift-lean` (24 frames):**
  - Whole-frame mean MAE: **`0.6750 -> 0.2454`** (**-63.6%**); peak MAE:
    **`1.0100 -> 0.3100`** (**-69.3%**).
  - Dark-body IoU: mean **`0.553 -> 0.887`**, minimum **`0.194 -> 0.740`**.
  - Key Phase A frames:
    - Tick `420`: MAE `0.39 -> 0.16`, `>8` `0.58% -> 0.14%`, IoU `0.393 -> 0.935`, `car_gt24` **`1312 -> 108` (-91.8%)**, `car_gt60` **`541 -> 14`**.
    - Tick `500`: MAE `0.44 -> 0.15`, `>8` `0.78% -> 0.13%`, IoU `0.559 -> 0.935`, `car_gt24` **`1143 -> 122` (-89.3%)**, `car_gt60` **`409 -> 6`**.
    - Tick `1042`: MAE `0.94 -> 0.28`, `>8` `1.53% -> 0.26%`, IoU `0.194 -> 0.828`.
    - Tick `1043`: MAE `0.92 -> 0.28`, `>8` `1.52% -> 0.24%`, IoU `0.230 -> 0.820`, `car_gt24` **`1670 -> 160` (-90.4%)**, `car_gt60` **`656 -> 40`**.
    - Tick `1044`: MAE `0.93 -> 0.28`, `>8` `1.54% -> 0.26%`, IoU `0.221 -> 0.791`, `car_gt24` **`1708 -> 184` (-89.2%)**, `car_gt60` **`644 -> 32`**.
    - Tick `1050`: MAE `0.98 -> 0.30`, `>8` `1.62% -> 0.31%`, IoU `0.244 -> 0.815`.
    - Tick `1060`: MAE `1.01 -> 0.31`, `>8` `1.68% -> 0.30%`, IoU `0.224 -> 0.788`, `car_gt24` **`1662 -> 261` (-84.3%)**, `car_gt60` **`697 -> 81`**.
- **`c8-offroad-dust` (18 frames):**
  - Whole-frame mean MAE: **`0.7733 -> 0.1550`** (**-80.0%**); peak MAE:
    **`1.3200 -> 0.2400`** (**-81.8%**).
  - Dark-body IoU: mean **`0.538 -> 0.961`**, minimum **`0.312 -> 0.855`**.
  - Key Phase A frames:
    - Tick `529`: MAE `0.69 -> 0.12`, `>8` `1.21% -> 0.08%`, IoU `0.594 -> 0.973`, `car_gt24` **`672 -> 78` (-88.4%)**, `car_gt60` **`274 -> 24`**.
    - Tick `560`: MAE `0.74 -> 0.15`, `>8` `1.34% -> 0.18%`, IoU `0.330 -> 0.928`, `car_gt24` **`1103 -> 39` (-96.5%)**, `car_gt60` **`611 -> 23`**.
    - Tick `1295`: MAE `1.16 -> 0.20`, `>8` `1.79% -> 0.18%`, IoU `0.312 -> 0.949`, `car_gt24` **`1431 -> 62` (-95.7%)**, `car_gt60` **`776 -> 25`**.
    - Tick `1320`: MAE `1.09 -> 0.20`, `>8` `1.63% -> 0.17%`, IoU `0.382 -> 0.986`.
    - Tick `1530`: MAE `1.32 -> 0.19`, `>8` `2.31% -> 0.23%`, IoU `0.500 -> 0.920`, `car_gt24` **`1085 -> 81` (-92.5%)**, `car_gt60` **`434 -> 12`**.

### Remaining bounded residuals (**observed** / **inferred**)

Zoomed triptych inspection after the `FUN_00423c50` pre-body pass-order fix
confirms zero windshield/hood smoke overdraw (`c8:560` `tan_on_dark_O = 0`) and
matching lean direction and dust/smoke plumes. Remaining localized pixel
differences are bounded and decompose into:

1. **Wheel-spoke spin phase (**observed**):** Single-pixel bright rim dots on
   the front and rear tires differ by a few pixels in `c3` and `c8`.
2. **Skid-mark 2×2 LCG dithering (**observed** / **inferred**):** Native
   `NativeSkidRasterPool` uses a private LCG rather than the game's shared RNG,
   causing minor single-record lifetime/dither fade deltas along the aligned
   skid tracks (`c3:1043..1060`).
3. **Sub-pixel ribbon edge & fixed-point rounding (**inferred**):** Faint
   1–2 px edge noise deltas in the trailing dust/smoke plume (`c8:560`,
   `c8:1530`, `c3:1043`), consistent with `float32`/x87 truncation vs double
   projection inputs and edge slope rounding.
4. **Unexercised themes/flags (**unverified**):** Dust kinds 4 (`theme 1`) and
   5 (`theme 9`) follow the disassembled table, without live captures on those
   themes; the writer for `FUN_00413220` bit `0x10` rise flag (`0x41ff2d`
   passes `0`) remains unlocated.

## Regression check across retained cached captures (**observed**)

All previously matching retained cached captures re-checked with `compare`:

- **26 / 26 MATCH** (`first_raw_divergence: null`): `bridge-c10` (6,450 ticks,
  `raw_pos_dist <= 7.12e-6`), `wall-hit-c0` (360 ticks, `raw_pos_dist <= 5.00e-6`),
  `c11-bridge-underpass`, `c4-ramp-jump` (1,398 ticks), `c4-shadow-bounce`,
  `c4-shadow-bounce-dense` (1,456 ticks, 140 frames; mean frame MAE also
  improved `0.1972 -> 0.1592` due to the recenter/smoke fixes), `batch-*` × 7
  (`c3-m5`, `c9-m0`, `c14-m6`, `c19-m3`, `c24-m7`, `c29-m4`, `c33-m1`),
  `boost-c20`, `boost-c23-red`, `boost-c23-rev`, `glue-c23`, `glue-c23b`,
  `haz-c23-oil`, `haz-c24-t2hit`, `haz-c24-type2`, `haz-c32-t5`, `offroad-c23`,
  `offroad-c8`, `spin-c32-pos`, `spin-c32-zero`.
- Known pre-existing post-event exceptions unchanged:
  - `c4-bounce`: matches through tick 2802; diverges at known landing tick 2803
    (`raw_pos_z`, upstream open tick-823 speed residual per
    `MCR-10-COURSE-4-BOUNCE.md`).
  - `false-start-c0`: matches countdown & false-start destruction; diverges at
    post-death tick 44 (intentional unmodeled dead-car physics per
    `MCR-10-RACE-LIFECYCLE.md`).

## Tests & reproduce commands

New and updated unit/asset checks in `tests/simulation/original_physics_test.cpp`
(`test_original_model_contact_anchors`, `test_drift_lean_and_offroad_dust`) and
`tests/render/vehicle_render_data_test.cpp` (`load_pinned_smoke_noise_table`,
`fallback_smoke_noise_table`, `build_native_smoke_alpha_lut`,
`native_smoke_kind_rgb565_components`, `native_smoke_kind_scale`,
`build_native_smoke_ribbon_quads`, `composite_native_smoke_ribbons_rgb565`
including layer visibility occlusion & zero-alpha invariance).

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 -m unittest discover -s tests -p 'test_*.py'
python3 analysis/scripts/check_docs.py

python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c3-drift-lean/original \
  --out-dir analysis/raw/qa-harness/c3-drift-lean/recheck
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c8-offroad-dust/original \
  --out-dir analysis/raw/qa-harness/c8-offroad-dust/recheck
```
