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
- **Countdown freeze gate (`0x4201c9..0x420213`):** frozen when
  `coord+0x16d8 == 2` and `0 <= coord+0x41078 < 3`; `0x4201fd` zeroes all car inputs.
- **Ground and driver fields (`0x40a1d4..0x40a249`, `0x404240`, `0x40874a`, `0x40d2b0..0x40d320`, `0x447f50`):**
  `car0+0x730` is `QWORD speed` (`double`), `car0+0x7b0` is `QWORD ground_z`, `car0+0x7b8` is `DWORD surface_layer`
  sign-extended from `[face+0xc]`, `car0+0xb64` is `DWORD ground_face_idx`,
  `car0+0x8a8` is `float steer_target`, `car0+0xb78` is `float throttle_target`,
  and `driver_mgr+0x10 / +0x11` receive player 0 `int8_t` steer/throttle (`-100 / 0 / +100`).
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
  (`SHA-256 b1df0cf8318e9d7873fa01bb0bd0f52769c6775bc1113c5f4275e46948e0af8b` verified
  across consecutive runs via `lld-link /Brepro`) using `clang --target=i686-pc-windows-msvc`,
  `llvm-dlltool`, and `lld-link`, with undecorated `DirectInputCreateA` export verified via
  `objdump -p`. The live Wine runs recorded below executed against the identical machine-code
  build (`SHA-256 90028fadb965c39059a386486820441210e06b999a57ee79b0feb21324150485`, prior to
  adding `/Brepro` and fixing two comment lines in `qa_telemetry.h`).
- **Observed live batch Wine + Native differential comparison (`left_turn`, `course 0`, `model 2`):**
  `python3 analysis/scripts/mcr_qa_harness.py compare --scenario left_turn --course 0 --model 2 --iso /mnt/asphalt --out-dir analysis/raw/qa-harness/verify-left-turn`
  exited `0` with `original_sim_ticks: 360`, `native_ticks: 360`,
  `aligned_ticks: 360` (`mcr09-drive-replay`), populated camera telemetry
  (`(5143, 1925) -> (5165, 1918)`), `first_raw_divergence` at `sim_tick 0`
  (`raw_planar_pos` `2.49988` vs `0.00035`), `first_relative_divergence` at
  `sim_tick 4` (`speed` `0.094297` vs `0.208333`), and 5 rendered triptychs
  (`mae_rgb`: `0.1259` at tick `0`, `26.23` at tick `119`, `23.45` at tick `180`,
  `31.46` at tick `240`, `39.95` at tick `359`).
- **Observed cached Native re-comparison:** Running `compare` against
  `analysis/raw/qa-harness/verify-left-turn/original` without launching Wine
  (`verify-cached`) exited `0` in `7.747s` (`360` aligned ticks).
- **Observed interactive play smoke test (`verify-play`, `course 0`, `model 2`):**
  - `play start` reached `STATE=PAUSED` (`PID 51540`, `LAST_SIM_TICK=0`,
    `POS_X=-0.021478`, `POS_Y=-2.499950`, `YAW=1.570796`).
  - `play status` confirmed `alive: true`, `telemetry_records: 1`, and
    `frame_000000.ppm`.
  - `play step --ticks 60 --keys up` stepped to `LAST_SIM_TICK=60`
    (`POS_Y=-2.390199`, `SPEED=0.691109`, `MASK=0x00000001`).
  - `play step --ticks 60 --keys up,left --compare-native` stepped to
    `LAST_SIM_TICK=120` (`COUNTDOWN_STAGE=1`, `MASK=0x00000005`), producing
    `aligned_ticks=121` (`first_relative_divergence` at `sim_tick 3` on `speed`)
    and `triptych_000120.png` (`mae_rgb=26.34`); pre-HUD frame inspection showed
    Original triggering a false-start explosion when holding throttle during the
    red-light countdown while `main`-branch Native drove forward.
  - `play stop` exited `0` (`stopped: true`, `sim_records: 121`, `STATE=STOPPED`),
    and prefix checks confirmed `drive_c/windows/syswow64/dinput.dll` (`306316`
    bytes) restored with `dinput.wine-builtin.dll` and `drive_c/qa-io` absent.
