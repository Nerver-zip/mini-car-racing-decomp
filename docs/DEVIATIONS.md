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
| D-01 | Graphics backend | Win32/DirectDraw software rendering into a 16-bit surface. | MCR-05/06 viewer uses SDL3 + OpenGL 3.3 Core; the default GPU path draws per-face indexed textures. See [ADR-0002](decisions/0002-NATIVE-VEHICLE-RENDERER.md). | Linux-native, portable viewer. | The optional CPU scanline path reproduces recovered `FUN_004142e0` integer stepping and an RGB565 resolve; the GPU path is a comparison tool and is not claimed pixel-equivalent. | Intentional |
| D-02 | Window/input | DirectDraw window and Win32 input. | SDL3 window, keyboard and mouse for an inspection viewer. | Platform adaptation. | No original input handling or timing is reproduced. | Intentional |
| D-03 | Asset access | Reads `datfile.dat` through the original executable's I/O. | The viewer and tools read a local `datfile.dat` directly through the portable index parser, after hash checks in validation. | Run without Wine or the original executable. | Index and resource bytes are verified against the pinned hash; original I/O behavior is not reproduced. | Intentional |
| D-04 | Executable-owned data | Wheel-cap texture lives inside the original executable image. | Tools read the 64×16 indexed region at file offset 397432 only after checking the executable hash; nothing is bundled. | Needed for the supported wheel assembly without redistributing it. | Valid only for the pinned build. | Intentional |
| D-05 | Filesystem paths | Original install/media layout. | Default local paths `extracted/asphalt-duell/datfile.dat`, `original/`, ignored by Git. | Provenance and legal boundary; see [LEGAL.md](LEGAL.md). | Path handling only. | Intentional |
| D-06 | Runtime reference | Original runs on Windows. | Reference observations come from the isolated headless Wine/Xvfb runner at 640×480×16. | Safe, reproducible observation. | Wine-specific behavior (for example backbuffer metadata) is recorded as such in evidence. | Intentional |

## Maintenance

Add a row when a PR introduces a difference on purpose; give it the next ID,
and fill all six columns. Change *Kind* to `Temporary` if the difference is
meant to be removed, and delete the row only when the code no longer differs.
