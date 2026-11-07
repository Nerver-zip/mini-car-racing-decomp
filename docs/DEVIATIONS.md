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
| D-02 | Window/input | DirectDraw window and Win32 input. | SDL3 window, keyboard and mouse for an inspection viewer. | Platform adaptation. | No original input handling or timing is reproduced. | Intentional |
| D-03 | Asset access | Reads `datfile.dat` through the original executable's I/O. | The viewer and tools read a local `datfile.dat` by path through the portable index parser (`parse_datfile_index`), which checks structural bounds only. | Run without Wine or the original executable. | The viewer does not hash `datfile.dat`. The pinned SHA-256 is checked by the hash-gated asset tests and the canonical validation scripts (for example `analysis/scripts/run_canonical_dat_asset_test.py` and `run_mcr06_asset_validation.py`). Original I/O, short-read and malformed-file behavior is not reproduced. | Intentional |
| D-04 | Executable-owned data | The wheel-cap texture (64×16 indexed region with 16 palette words and 1,024 samples) lives inside the original executable image at file offset 397432. | The viewer decodes that region from a local executable (default `original/asphalt-duell/AsphaltDuell.exe`, or `--exe`) only after its SHA-256 matches the pinned build. Nothing is bundled. A non-matching executable is an error. If the default executable is absent, the viewer uses a diagnostic fallback instead of the original texture; an explicitly named missing executable is also an error. | Needed for the supported wheel assembly without redistributing the executable. | Valid only for the pinned build. The whole executable is read into memory to compute the hash before the region is decoded. | Intentional |
| D-05 | Filesystem paths | Original install/media layout. | Default local paths `extracted/asphalt-duell/datfile.dat` and `original/asphalt-duell/AsphaltDuell.exe`; both directories are ignored by Git. Paths can be overridden with `--dat` and `--exe`. | Provenance and legal boundary; see [LEGAL.md](LEGAL.md). | Path handling only. | Intentional |
| D-06 | Course-world display | The original course loader builds height and triangle spatial data queried by original routines; their visible draw role and materials remain unresolved. The separate background path draws tile patterns before generic scene submission. | `mcr_track_viewer` displays a navigable partial tile-map composition for the 35 confirmed Liga A-G stages, a direct source-grid plane, and a free-camera preview that projects decoded source tiles onto the decoded heightfield. The preview maps the raster viewport center through a centered, aspect-preserving projection. | Explore decoded course data while reconstructing the visible background path. | The heightfield tile projection and camera pose are inferred, not an original transform. With the tile texture on, terrain outside the projected footprint is slate blue; empty references are magenta and unpopulated cells gray. Turning the texture off returns the elevation-color diagnostic. Resources 0-2 use observed raster cameras; resources 3-34 use tile-coverage navigation starts. Free-camera pan maps back to the corresponding raster location through the inverse inferred projection. All 35 raster starting views have complete tile references and no uncovered black pixels; source textures upload for all 35, downsampled as needed. The sampled original/native background comparisons still leave 1,319, 1,003, and 50 pixels unexplained. Static scenery resource/transform/material mapping, the original 3D course scene, vehicle/HUD integration, and race-scene parity remain open. | Temporary |

## Maintenance

Add a row when a PR introduces a difference on purpose; give it the next ID,
and fill all seven columns. Change *Kind* to `Temporary` if the difference is
meant to be removed, and delete the row only when the code no longer differs.

Differences caused by the reference environment (for example the isolated
Wine/Xvfb runner used to observe the original) are verification boundaries,
not implementation deviations. Record them in [COMPARISON.md](COMPARISON.md).
