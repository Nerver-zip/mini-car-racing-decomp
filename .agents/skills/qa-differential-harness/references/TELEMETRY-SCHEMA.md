---
title: "QA Harness Telemetry Schema"
summary: "Current 512-byte binary telemetry layout and 256-byte prefix, key bitmasks, status flags, and canonical AsphaltDuell.exe memory offsets emitted by the PE32 dinput.dll QA shim."
category: specification
status: current
tags:
  - qa-harness
  - telemetry
  - reverse-engineering
---

# QA harness telemetry schema (`MQA1` v2)

Every tick inside `FUN_0041f0d0` (`0x41f234 -> FUN_004201b0`), the PE32 shim in
[dinput_qa_shim.c](../../../../analysis/qa_harness/shim/dinput_qa_shim.c) appends
one packed 512-byte `QaTelemetryRecord`
([qa_telemetry.h](../../../../analysis/qa_harness/shim/qa_telemetry.h)) to
`C:\qa-io\telemetry.bin`.

## Record header and flags

| Offset | Size | Type | Field | Source (canon. `75df2508...`) |
| --- | ---: | --- | --- | --- |
| `0x00` | 4 | `u32` | `magic` | Constant `0x3141514d` (`MQA1`) |
| `0x04` | 2 | `u16` | `version` | `2` (legacy v1 uses 256 bytes) |
| `0x06` | 2 | `u16` | `flags` | Bitmask (`QA_FLAG_*`) |
| `0x08` | 4 | `u32` | `game_tick` | `coord+0x16d4` |
| `0x0c` | 4 | `u32` | `virtual_ms` | Deterministic 120 Hz synthetic clock |
| `0x10` | 4 | `i32` | `race_type` | `coord+0x16d8` (`1` = Zeitfahren, `2` = multi-car; countdown `0..2` gated in all modes) |
| `0x14` | 4 | `i32` | `countdown_stage` | `coord+0x41078` (`0..2` frozen, `>=3` active) |
| `0x18` | 4 | `u32` | `course_id` | `coord+0x414b0` |
| `0x1c` | 4 | `u32` | `participant_count` | `coord+0x41000` |
| `0x20` | 4 | `u32` | `rng_state` | `*(uint32_t*)0x00470c4c` |
| `0x24` | 4 | `i32` | `ground_face_idx` | `car0+0xb64` (`-1` off mesh) |
| `0x28` | 4 | `i32` | `recovery_timer` | `car0+0x878` |
| `0x2c` | 4 | `i32` | `inv_hz` | `car0+0x8b8` |

Flag bits (`flags`):

- bit `0` (`0x01`): `QA_FLAG_COUNTDOWN_FROZEN`
- bit `1` (`0x02`): `QA_FLAG_ON_GROUND` (`car0+0x7a5 != 0`)
- bit `2` (`0x04`): `QA_FLAG_ACTIVE_CAR` (`car0+0x795 != 0`)
- bit `3` (`0x08`): `QA_FLAG_FRAME_CAPTURED` (pre-HUD `640x460` PPM written)
- bit `4` (`0x10`): `QA_FLAG_INTERACTIVE`
- bit `5` (`0x20`): `QA_FLAG_SLIDING` (legacy low byte of slope azimuth, unreliable as a slide flag)
- bit `6` (`0x40`): `QA_FLAG_FALSE_START` (`0 <= countdown_stage <= 2`, `car0+0xad1 != 0`, and `car0+0x795 == 0`)

## Vehicle pose, kinematics, controls, and counters

| Offset | Size | Type | Field | Offset (`car0 = coord + 0x234b8`) |
| --- | ---: | --- | --- | --- |
| `0x30..0x47` | 24 | `f64[3]` | `pos_{x,y,z}` | `+0x6f8, +0x700, +0x708` |
| `0x48..0x5f` | 24 | `f64[3]` | `vel_{x,y,z}` | `+0x710, +0x718` (camera), `+0x748` (world vertical velocity) |
| `0x60..0x6f` | 16 | `f64[2]` | `planar_v{x,y}` | `+0x738, +0x740` (world planar velocity matching Native `vel_x, vel_y`) |
| `0x70..0x87` | 24 | `f64[3]` | `fwd_{x,y,z}` | `+0x750, +0x758, +0x760` |
| `0x88..0xa7` | 32 | `f64[4]` | `yaw, pitch, roll, ground_z` | `+0x770, +0x780, +0x788, +0x7b0` |
| `0xa8` | 4 | `f32` | `speed` | `(float)*(double*)(car0+0x730)` |
| `0xac..0xcb` | 32 | `f32[8]` | `visual_steer..half_extent` | `+0x778, +0x790, +0x894, +0x898, +0x8a8, +0xb78, +0x7dc, +0x80c` |
| `0xcc` | 4 | `i32` | `driver_buttons` | `+0x89c` |
| `0xd0..0xd1` | 2 | `i8[2]` | `driver_steer_i8, driver_throt_i8` | `input_mgr+0x10, +0x11` |
| `0xd2..0xd5` | 4 | `i8,i8,u8,u8` | `surface_layer, sliding, grip_state, grip_prev` | `(int8)car0+0x7b8`, `+0x8b0`, `+0x8b4`, `+0x8b5` |
| `0xd6..0xd9` | 4 | `u8[4]` | `skid_phases` | `+0xb31..+0xb34` |
| `0xda` | 1 | `u8` | `input_mask` | `up=1, down=2, left=4, right=8, space=16, r=32` |
| `0xdc..0xe3` | 8 | `i32[2]` | `camera_x, camera_y` | `engine_root+0xbfb8+0x3d8, +0x3e8` (`engine_root = *(0x46f164)`) |
| `0xe4` | 4 | `u32` | `sim_tick_index` | `0..N-1` when unfrozen, else `0xffffffff` |
| `0xe8` | 4 | `u32` | `call_seq` | Monotonic step count from race entry |

## Extended channels

The 256-byte prefix ends with race and clamped counters at `0xec..0xff`.
See [the packed record](../../../../analysis/qa_harness/shim/qa_telemetry.h)
and [decoder](../../../../analysis/qa_harness/telemetry.py) for every width.
V2 adds 16 floats and four integers at `0x100..0x14f`. Semantics 4 stores
`ORC1` at `0x150`, hazard cooldown at `0x154`, five doubles at `0x158..0x17f`
and nine signed words of 32 bits at `0x180..0x1a3`. Require the marker on
each sample. The old padding has no measurement value. Use `face_id` for
`+0xb60`, `surface_layer` for `+0x7b8` and `grip_state` for `+0x8b4`.
Run `python3 analysis/scripts/mcr_qa_harness.py oracle --schema` for the
semantic mapping, comparison widths and absolute error budgets.
