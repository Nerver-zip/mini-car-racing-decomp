---
title: "QA Differential Harness Binary Signatures and Validation Evidence"
summary: "Exact x86 instruction verification on canonical AsphaltDuell.exe (75df2508...) for all 15 shim hook sites, DirectInput vtable expectations, Lock/Unlock layout, and end-to-end verification records."
category: evidence
status: current
tags:
  - qa-harness
  - evidence
  - reverse-engineering
  - verification
---

# QA differential harness evidence

## Canonical executable pinned for all RVAs and offsets

- Path: `/mnt/asphalt/AsphaltDuell.exe` (read-only ISO9660 mount)
- SHA-256 (observed): `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Image base / `.text`: `0x00400000`, `.text` starting at VA `0x00401000` (raw file offset `0x1000`)

## Verified `.text` hook sites (observed via `objdump -d -M intel`)

| Hook symbol | Call VA | Instruction | Expected callee | ABI & role |
| --- | --- | --- | --- | --- |
| `init_step` | `0x0041f103` | `e8 a8 10 00 00` | `0x004201b0` | `__thiscall char(void* coord)` initial step |
| `clk_init0` | `0x0041f121` | `e8 0a 7c 00 00` | `0x00426d30` | `__cdecl uint32_t(void)` loop start ms |
| `clk_init1` | `0x0041f134` | `e8 f7 7b 00 00` | `0x00426d30` | `__cdecl uint32_t(void)` secondary ms |
| `clk_loop` | `0x0041f13d` | `e8 ee 7b 00 00` | `0x00426d30` | `__cdecl uint32_t(void)` virtual clock |
| `inp_poll` | `0x0041f17d` | `e8 ce 8d 02 00` | `0x00447f50` | `__thiscall void(void* driver_mgr)` at `tick % 6 == 0` |
| `clk_paus0` | `0x0041f189` | `e8 a2 7b 00 00` | `0x00426d30` | pause start ms |
| `msg_pump` | `0x0041f190` | `e8 db 76 00 00` | `0x00426870` | Win32 pump / clear headless focus-loss (`engine_root+0xc5cc == 1`) |
| `clk_paus1` | `0x0041f1a2` | `e8 89 7b 00 00` | `0x00426d30` | pause end ms |
| `clk_dlg0` | `0x0041f1c8` | `e8 63 7b 00 00` | `0x00426d30` | dialog start ms |
| `clk_dlg1` | `0x0041f1e3` | `e8 48 7b 00 00` | `0x00426d30` | dialog end ms |
| `clk_sleep` | `0x0041f20a` | `e8 21 7b 00 00` | `0x00426d30` | sleep spin ms |
| `loop_step` | `0x0041f234` | `e8 77 0f 00 00` | `0x004201b0` | `__thiscall char(void* coord)` 120 Hz step |
| `loop_rend` | `0x0041f24f` | `e8 6c 23 00 00` | `0x004215c0` | `__thiscall char(void* coord)` frame render |
| `clk_fps` | `0x0041f331` | `e8 fa 79 00 00` | `0x00426d30` | FPS counter ms |
| `scn_unlk` | `0x004218c8` | `e8 b3 fd 01 00` | `0x00441680` | `__thiscall void(void* ddraw_mgr, uint16_t** pp_pixels)` |

## Additional observed offsets & ABI checks

- **Virtual clock formula (`0x41f13d..0x41f173`):** `target_tick = ((now - start) * 120) / 1000`
  computed via `0x10624dd3 >> 6`. `ms_for_tick(t)` computes exact groups of 3 ticks
  per 25 ms (`+0/+9/+17`) so `target_tick == coord+0x16d4` without sleep spins or catch-up skips.
- **Countdown freeze gate & false-start penalty (`0x4201c9..0x420213`, `0x420fb0..0x421164`, `0x4210dc`):**
  `FUN_00420fb0` steps `coord+0x41078` through pre-green stages `0..2` across
  `360` ticks before turning green (`stage == 3` at `361` steps). While
  `0x4201c9` explicitly calls `0x40d2b0` only for `race_type == 2`, holding
  throttle pre-green in Zeitfahren (`race_type == 1`) crosses the start trigger
  (`car0+0xad1`, `0x4210dc`), invoking `0x40eb50` and clearing `car0+0x795`
  (jump-start penalty). The shim therefore gates injected inputs whenever
  `0 <= coord+0x41078 < 3` unless `ALLOW_FALSE_START=1` is set (`QA_FLAG_FALSE_START`
  bit `6`).
- **Ground, velocity, and driver fields (`0x40a1d4..0x40a249`, `0x404240`, `0x40874a`, `0x40d2b0..0x40d320`, `0x447f50`):**
  `car0+0x730` is `QWORD speed` (`double`), `car0+0x738/+0x740` (`planar_vx/vy`)
  store the true 2D world driving velocity matching `MCR-10`
  `OriginalVehicleState.vel_x/vel_y` (while `car0+0x710..+0x720` hold smoothed
  pose/camera state), `car0+0x7b0` is `QWORD ground_z`, `car0+0x7b8` is `DWORD surface_layer`
  sign-extended from `[face+0xc]`, `car0+0xb64` is `DWORD ground_face_idx`,
  `car0+0x8a8` is `float steer_target`, `car0+0xb78` is `float throttle_target`,
  and `driver_mgr+0x10 / +0x11` receive player 0 `int8_t` steer/throttle (`-100 / 0 / +100`,
  where left steer = `-1.0` in Original / `MCR-10` vs `+1.0` in `MCR-09`).
- **Focus-loss hang (`0x426870..0x42692b`):** `0x4268da..0x42691e` blocks inside
  `GetMessageA` while `*(uint32_t*)(engine_root + 0xc5cc) == 1`; `hook_msg_pump`
  clears headless focus-loss `1 -> 0` after draining `PeekMessageA`.
- **Engine root vs race coordinator (`0x42225a..0x42227b`, `0x4216ce`, `0x441740`):**
  `*(uint8_t**)0x0046f164` (`engine_root`) owns `ddraw_mgr` (`+0xbfb8`, rendered
  camera at `+0x3d8/+0x3e8`) and `window_state` (`+0xc5cc`), while `ECX`/`ESI`
  passed into `FUN_0041efe0` -> `0x4201b0`/`0x4215c0` is the distinct
  `race_coord` object owning `tick` (`+0x16d4`), `car0` (`+0x234b8`),
  `countdown_stage` (`+0x41078`), and `course_id` (`+0x414b0`).
- **Pre-HUD surface stride (`0x4216d3..0x4218c8`, `0x4418c0`, `0x441680`):**
  `0x4418c0` locks `(640, 460)` and writes `stride_words` (`lPitch >> 1`) into
  `[caller_esp+0x1c]` (`pp_pixels[2]`). `hook_scene_unlock` ends with `ret 0x4`
  matching `0x441680` callee cleanup.
- **DirectInput vtable requirement (`0x42a702..0x42a7ad`, `0x42b6b0..0x42b6f0`):**
  `0x42a71d` calls `IDirectInputA::GetDeviceStatus` (`vtbl+0x14`) on `GUID_SysKeyboard`
  (`0x45e448`) and skips `CreateDevice` unless it returns `DI_OK = 0`.
  `0x42ad99` calls `IDirectInputA::EnumDevices` (`vtbl+0x10`) for joysticks; returning
  `DI_OK` without invoking the callback yields 0 joysticks. `0x42b6cd` polls
  256 keyboard bytes at `[vtbl+0x24]`.

## PE32 shim build & runtime validation

- **Observed deterministic PE32 shim build:** `python3 analysis/qa_harness/build_shim.py`
  builds `analysis/raw/qa-harness/bin/dinput.dll` reproducibly
  (`SHA-256 c812b82ef4c5c5171dd9d3b2f5bff0f65249b536825f44d36e0a02e88edaa4ae` verified
  across consecutive runs via `lld-link /Brepro`) using `clang --target=i686-pc-windows-msvc`,
  `llvm-dlltool`, and `lld-link`, with undecorated `DirectInputCreateA` export verified via
  `objdump -p`.
- **Observed live green-light Original capture & MCR-10 comparison (`left_turn`, `course 0`, `model 2`, `variant 8`):**
  - `python3 analysis/scripts/mcr_qa_harness.py capture-original --scenario left_turn --course 0 --model 2 --iso /mnt/asphalt --out-dir analysis/raw/qa-harness/cached-green-left-turn/original`
    exited `0` with `total_records: 720` (`360` countdown-frozen + `360` green-light `sim_records`),
    `run_status.outcome: valid_drive` (`false_start_detected: false`, `max_speed: 2.148185`),
    generated `original_replay.mcrtrace` (`MCR-ORIGINAL-REPLAY 1 1`), and cleanly restored `syswow64/dinput.dll` (`306316` bytes, `dinput.wine-builtin.dll` and `drive_c/qa-io` absent).
  - Cached comparison against unmodified `mcr-10a-dynamics-foundation` (`1138165`) `mcr_race_viewer`
    (`verify-mcr10-left-turn`) exited `0` with `native_mode: original-drive-replay`,
    `native_schema: original_vehicle_state`, `aligned_ticks: 360`, exact straight-launch parity
    through tick `90` (`speed_diff <= 4e-6`, `planar_vel_diff <= 4e-6`, `raw_yaw_diff_rad = 4e-6`),
    and pixel parity `mae_rgb: 0.2257` at tick `0` and `0.2313` at tick `119` (`99.85%` pixels
    within `8`, remaining diff limited to gantry green start lights). Divergence during left-turn
    sliding (`grip=0`) first exceeded `0.05` planar displacement at `sim_tick 172` (`0.051412`),
    peaking at `raw_pos_dist: 0.336319` (`sim_tick 293`).
  - `python3 tests/test_qa_harness_integration.py -v` passed `4/4` (`13.281s`), covering
    multi-context `MCR-ORIGINAL-REPLAY` (`(0,2,8)`, `(0,0,0)`, `(11,7,12)`), full `left_turn`
    `MCR-10` comparison (`input_steering == -1.0`), fail-closed false-start rejection vs explicit
    `--allow-false-start` classification on `verify-left-turn/original`, and `MCR-09` fallback.
- **Earlier pre-countdown-fix baseline runs (built with identical shim ABI prior to `c812b82ef...`):**
  - `verify-left-turn` against `main`-branch `mcr09-drive-replay` (`360` ticks, now classified as
    `false_start`) and cached `verify-cached` (`7.747s`).
  - Interactive play smoke test (`verify-play`, `course 0`, `model 2`): `play start`, `play status`,
    `play step 60 up`, `play step 60 up,left --compare-native` (`triptych_000120.png` observed
    Original's countdown false-start explosion under throttle vs Native driving forward), and `play stop`.
