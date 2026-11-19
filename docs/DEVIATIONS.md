---
title: "Intentional Deviation Register"
summary: "Records where the current implementation deliberately differs from the original game (platform, graphics backend, asset access) and the boundary of each difference. Check it before treating a mismatch as a bug; it does not list missing features."
category: tracking
status: current
tags:
  - deviations
  - fidelity
  - platform
---

# Intentional deviation register

Only differences that exist in the current implementation and were chosen on
purpose are listed. A missing or incomplete reconstruction is **not** a
deviation; track it in [FUNCTION_MAP.md](FUNCTION_MAP.md) or the
[roadmap](ROADMAP.md). Do not add speculative future deviations.

| ID | Area | Original behavior | Reconstructed behavior | Reason | Verification boundary | Kind |
| --- | --- | --- | --- | --- | --- | --- |
| D-01 | Graphics backend | Win32/DirectDraw software rendering into a 16-bit surface. | The MCR-05/06 viewer uses SDL3 with an OpenGL 3.3 Core context. The default GPU path draws per-face indexed textures with an orbit inspection camera. See [ADR-0002](decisions/0002-NATIVE-VEHICLE-RENDERER.md). | Linux-native, portable viewer. | The optional CPU scanline path (`E`) applies the recovered `FUN_004142e0` integer edge/span and UV stepping and the observed RGB565 resolve. Neither path is compared against original frames, and the GPU path is not claimed pixel-equivalent. The original picker projection is reproduced only by the opt-in native picker camera. | Intentional |
| D-02 | Window/input | DirectDraw window and Win32 input. | SDL3 window, keyboard and mouse; the A1 drive mode maps W/Up, S/Down, A/Left and D/Right to modern controls. | Linux-native interaction and a practical driving interface while original slot defaults remain unknown. | The native mapping is not claimed to match DirectInput defaults. The 120 Hz target is instruction-backed, but the SDL event sampling and bounded catch-up policy are not original timing behavior. | Intentional |
| D-03 | Asset access | Reads `datfile.dat` through the original executable's I/O. | The viewer and tools read a local `datfile.dat` by path through the portable index parser (`parse_datfile_index`), which checks structural bounds only. | Run without Wine or the original executable. | The viewer does not hash `datfile.dat`. The pinned SHA-256 is checked by the hash-gated asset tests and the canonical validation scripts (for example `analysis/scripts/run_canonical_dat_asset_test.py` and `run_mcr06_asset_validation.py`). Original I/O, short-read and malformed-file behavior is not reproduced. | Intentional |
| D-04 | Executable-owned data | Two read-only regions live inside the original executable image: the wheel-cap texture (64×16 indexed region with 16 palette words and 1,024 samples at file offset 397432) and the smoke/dust noise table (256×32 `uint8` ramp at VA `0x46484c`, file offset 411724, 8,192 bytes). | The viewer and render library decode both regions from a local executable (default `original/asphalt-duell/AsphaltDuell.exe`, or `--exe`) only after its SHA-256 matches the pinned build. Nothing is bundled. A non-matching executable is an error. If the default executable is absent, the viewer uses deterministic diagnostic fallbacks instead of the original bytes; an explicitly named missing executable is also an error. | Needed for exact wheel-cap textures and `FUN_0043a090` smoke/dust compositing without redistributing the executable. | Valid only for the pinned build. The whole executable is read into memory to compute the SHA-256 hash once per load before the requested region is decoded. | Intentional |
| D-05 | Filesystem paths | Original install/media layout. | Default local paths `extracted/asphalt-duell/datfile.dat` and `original/asphalt-duell/AsphaltDuell.exe`; both directories are ignored by Git. Paths can be overridden with `--dat` and `--exe`. | Provenance and legal boundary; see [LEGAL.md](LEGAL.md). | Path handling only. | Intentional |
| D-06 | Course-world display | The original course loader builds height and triangle spatial data queried by original routines; their visible draw role and materials remain unresolved. The separate background path draws tile patterns before generic scene submission. | `mcr_track_viewer` opens on the camera-aligned tile raster and switches with `V` to a navigable textured-heightfield survey view with the indexed DAT course-face surface visible. The survey maps decoded source tiles over the heightfield and face surface using an inferred face-to-road affine fit; a separate source-grid plane remains available. | Show the best-supported original-looking A-G environment at launch while keeping reconstructed 3D navigation accessible. | Raster camera states are observed for resources 0-2 and derived from tile coverage for resources 3-34. Survey texture placement and camera pose are inferred, not original transforms. Terrain outside the projected footprint is slate blue; empty references are magenta and unpopulated cells gray. Turning the texture off returns the elevation-color diagnostic. All 35 A-G starting views have complete tile references and no uncovered black pixels; source textures upload for all 35, downsampled as needed. The three sampled original/native background comparisons each match all 294,400 pixels after correcting cumulative prefix destinations. Static scenery resource/transform/material mapping, the original 3D course scene, vehicle/HUD integration, and race-scene parity remain open. | Temporary |
| D-07 | Terrain interpolation | FUN_0044cf80 performs a bilinear query over the stored height samples; the original terrain draw path is unverified. | The native preview bilinearly evaluates each source cell at four subdivisions per axis and renders the resulting mesh. | Make the recovered terrain-query surface smoother to inspect and follow during navigation. | The non-symmetric 2×2 saddle regression and native A1/G5 captures verify the preview only. No original draw tessellation or 3D-frame match is established. | Temporary |
| D-08 | Race scene composition | The original prepares visible faces with signed per-face group matrices and a normal-dot backface gate, then painter-sorts faces by integer average depth before span rendering over the course raster. | `mcr_race_viewer` uses the captured A1 mode-1 projection with a native approximation of the traced per-face gate and average-depth painter order. Wheel group matrices now follow the traced Z-pivot, X-spin, odd-group X-reflection and front-pair Z-steering order. Other selections reuse the A1 view diagnostically. | Compose the existing native course and vehicle paths while retaining an original-state replay. | One A1 body and wheel projection matches 198 captured records and bounds. The gate rebuilds normals from DAT geometry and uses a single captured `+0x244` basis and `+0x2c4/+0x2c8` pivot values; their live values and rotated original output are unavailable. Cropped original/native start and side views show two main tire discs, but body silhouette, scale, perspective, shading and shadow visibly differ; poses and cameras are unmatched. The former driven 20-degree three-group result came from using raw DAT byte +31 instead of the source-face runtime marker 0; this was corrected. A 40-logical-pixel owner threshold still checks native coverage only and is not the original visibility rule. The A1 drive uses captured light fields and traced per-face arithmetic with an inferred moving pose; live moving light fields and face-level parity remain unverified. The native maximum-steer 360-degree circle leaves the road; rotated behavior, road following, scanline parity, dynamic shadow formula and full-frame parity remain unverified. Other selections lack observed poses. | Temporary |
| D-09 | A1 driving model | The original updates the active driver through `FUN_00408590` and related routines; exact formulas, state units and camera relationship remain unresolved. | The native drive mode uses analyst-selected acceleration, drag, speed and steering parameters with a deterministic 120 Hz fixed-step loop. Wheelbase uses the DAT axle span and inferred raster scale; tire radius uses the DAT radius-to-axle-span ratio with that same scale. A frame accepts at most 250 ms and processes up to 30 fixed steps; swap-interval pacing is used when available, with a remainder-only 60 Hz delay fallback. Replay v2 records resets with monotonic session ticks. `--drive-live-replay` feeds fixture input through the live clock for reproducible timing diagnostics. | Deliver an interactive native A1 research slice while limiting unknown behavior to centralized parameters and scene adapters. | The original Win32 Up hold qualitatively confirms movement and wheel-spin change, without numeric state. Three bounded follow-ups produced no live driver or camera values: GDB 18.1 aborted before samples in one run, another stopped at vehicle selection, and a player-filtered hardware breakpoint produced no matching sample before its deadline. Native tests and screenshots verify internal determinism and coherent presentation only. The geometry fixture checks mirrored turns, steering release, a stable axle anchor and reset; a maximum-steer 360° diagnostic leaves the A1 road and does not verify curve following. Iris Xe offscreen and Xvfb/llvmpipe virtual-window replay timings are reported separately; neither measures keyboard responsiveness or the owner's physical display. Braking/reverse/steering parity, camera scale, dynamic vehicle pose and shadow semantics remain unverified against the original; wall time beyond the 250 ms cap is still discarded and reported. | Temporary |
| D-10 | Airborne ground-shadow quad bounds | The original shadow renderer is a separate model object whose quad is rebuilt from its own mesh records (`FUN_00417830`); its projected vertical extent under nonzero pitch comes from those records. | The native builds the shadow quad from the prepared body-mesh XY bounds plus the generated wheel-ring vertices, one construction shared with the body path. | Reuse the already-verified body/wheel bounds construction instead of reconstructing the separate shadow-mesh resource path. | Airborne placement is frame-verified on the dense course-4 jump (apex frame diff 5248 -> 55 px; tick 1040 frame-identical; the `2560*v118` sun rule is instruction-verified). Bounded residual: at mid-flight negative-pitch ticks the original's quad is up to ~14 px taller than the native's (offset up to (19,10) px at tick 1090); apex and touchdown match. Root cause suspected in the bounds construction under pitch, unverified. See [course-4 airborne render evidence](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md). | Temporary |

## Maintenance

Add a row when a PR introduces a difference on purpose; give it the next ID,
and fill all seven columns. Change *Kind* to `Temporary` if the difference is
meant to be removed, and delete the row only when the code no longer differs.

Differences caused by the reference environment (for example the isolated
Wine/Xvfb runner used to observe the original) are verification boundaries,
not implementation deviations. Record them in [COMPARISON.md](COMPARISON.md).

## 2026-11-18 multilayer query and drift smoke

- **`FUN_0044c4c0` overflow quirk not replicated.** The original returns a
  count of 0 (and skips its candidate-mark cleanup) when a query rectangle
  touches a 401st unique face, leaving stale `+0x10` dedup marks; the native
  keeps a capped 400-entry candidate list instead. No known course produces
  more than 400 unique faces in a car-sized anchor query, so the behavioral
  difference is unexercised.
- **Unexercised theme dust kinds and unlocated puff rise writer.**
  `FUN_0040b460`/`FUN_00413060` off-road 72-tick cooldown dust and the
  `FUN_004399a0`/`FUN_00439b20`/`FUN_0043a7d0`/`FUN_0043a090`/`FUN_0043aa10`
  ribbon compositor are reconstructed and frame-verified on `c3_drift_lean`
  (kind 1) and `c8_offroad_dust` (kind 2); the `0x46484c` noise table is loaded
  via D-04. Theme-1 snow/ice dust (kind 4) and theme-9 soot (kind 5) match the
  disassembled table (`{2,4,2,2,2,2,2,2,2,5}`), while theme-1/theme-9 runtime
  captures remain unverified, and the writer for `FUN_00413220` sub-object
  flag bit `0x10` (per-tick z rise; `0x41ff2d` initializes wheel trails with
  flags `0`) has not been located. Remaining single-pixel differences behind
  the wheels in `c3`/`c8` come from fixed-point ribbon edge rounding, the
  private LCG skid-mark phase (vs the original shared RNG), and wheel-spoke
  spin phase.
- **Course-24 reverse-phase drift.** After the tick-222 fixes the capture
  matches exactly through tick 222; a ~0.001/tick velocity drift then
  accumulates in the reverse phase and decides a tick-283 wall graze at the
  ellipse boundary (scaled distance within 3e-5 of the radius). The drive
  term responsible was not located after two analysis passes; the residual is
  documented in MCR-10-COURSE-CONTACT.md.
