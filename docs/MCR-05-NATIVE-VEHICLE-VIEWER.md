---
title: "Native Vehicle Viewer Guide"
summary: "How to build and run the SDL3/OpenGL vehicle viewer, its controls, material caveats and the complete-catalog validation command."
category: guide
status: current
tags:
  - viewer
  - usage
  - rendering
---

# MCR-05 — Native vehicle viewer

The viewer is an SDL3 window with an OpenGL 3.3 Core renderer. It reads the
local `datfile.dat` directly through the portable DAT index and vehicle-payload
parsers; it does not need Wine or the original executable to run. It is a
vehicle inspection tool, not a playable game.

## Build

Requirements are CMake 3.21+, Ninja, a C++20 compiler, SDL3 3.2+, and an
OpenGL 3.3-capable driver. The default `dev` preset builds the viewer and
requires those graphics packages. The `core` preset builds non-graphical tools
and tests without SDL3 or OpenGL:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure

cmake --preset core
cmake --build --preset core
ctest --preset core --output-on-failure
```

The project does not install packages on the host. Linux CI uses the pinned
Ubuntu 26.04 SDL3 development package, Mesa DRI and GLX runtime libraries,
the Xorg GLX server module, and Xvfb with GLX enabled; the native-renderer
smoke test verifies a real software OpenGL context and a synthetic draw. The
diagnostic renderer skips an sRGB visual requirement because it does not need
that color-space capability.

## Verify inputs and launch

The 8-by-13 map and payload layout are verified for the canonical Asphalt Duell
build. Before using local game data for research, run the existing independent
executable/DAT verifier:

```sh
python3 analysis/scripts/verify_vehicle_resources.py \
  original/asphalt-duell/AsphaltDuell.exe \
  extracted/asphalt-duell/datfile.dat
```

Then launch the viewer:

```sh
build/dev/mcr_vehicle_viewer --dat extracted/asphalt-duell/datfile.dat
```

The viewer defaults to `extracted/asphalt-duell/datfile.dat` if `--dat` is
omitted. It validates the DAT index and each selected payload before upload.
The current executable does not independently calculate the archive SHA-256;
the model map must only be used with the canonical DAT identified in
[ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md).

## Controls and status

- Keys `0`–`7` select a model; Page Up/Down cycle through model rows.
- Left/Right select variants `0`–`12`. `D` requests the native default alias
  (`-1`, which resolves to variant 0).
- Drag with the left mouse button to orbit, the right button to pan, and use
  the wheel to zoom. `R` restores automatic bounds framing.
- `W` toggles solid/wireframe; `C` toggles back-face culling; culling starts
  disabled because original winding behavior is not established.
- `U`/`O` decrease/increase steering and `I`/`K` decrease/increase spin by
  one 1/256-turn input unit. This is an interactive transform diagnostic, not
  live game animation; changing a pose preserves the selected texture and
  display mode.
- `T` toggles the texture atlas. `P` toggles the atlas between grayscale
  sample indexes and raw palette bytes shown in stored order.
- `M` reloads the selected DAT resource; Escape closes the viewer; `H` prints
  the controls to stdout.

The window title and stdout show the model index/name, variant, DAT ID, vertex
and face counts, triangle/quad counts, texture count, and active diagnostics.
When a vehicle has generated wheel geometry, the title also shows the
diagnostic steering and spin byte values (0–255, wrapping at the endpoints).
Only `Micro` (row 0) and `Kleinwagen` (row 1) are verified names. Other rows
are labeled by index. A failed resource load is reported in the window title
and terminal; the last successfully uploaded GPU scene remains owned until a
new one has been prepared and uploaded.

## Geometry and material display

The CPU-side mesh retains signed 32-bit source coordinates, original face
indices, raw color bytes, packed candidate UV words, texture selectors, and
unknown face fields. Active indices are validated before rendering. Quads are
split along diagonal 0–2 as `(0,1,2)` and `(0,2,3)`. The original integer
coordinates remain unchanged; GPU positions use a separately recorded viewer
transform that subtracts the bounds center and scales the largest bounds
extent to one.

The main panel applies indexed textures per face. The selector is a signed
byte: nonnegative selectors index the native texture descriptor table, while
negative values take the flat-color path. The viewer applies that traced
binding, the recovered coordinate scales and row-major address mask, nearest
indexed reads, and the 32-level palette ramp. Pixel-level parity still needs
matched original captures. The atlas remains a separate diagnostic: it
displays palette bytes in stored order, while grayscale mode displays sample
indexes. The fourth palette byte is retained by the CPU material view but is
not shown in the atlas.

The palette ramp and flat-face paths map source channels to red/green/blue and
reduce them to DirectDraw mask widths. The isolated Wine primary-surface log
records RGB565 masks for its 640×480×16 mode; other modes are not covered, and
the raw `GetPixelFormat` return structure has not been captured. Transformed
lighting, exact quad-edge rounding, row orientation relative to the picker,
live wheel-angle values, and original pixel parity remain unresolved. The
wheel pose controls visualize the statically traced matrix order but do not
apply the native 8.8 dynamic-wheel projection. See the
[MCR-06 evidence note](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).

## Repeatable local catalog validation

Run all 104 resources in an isolated virtual X server with software OpenGL:

```sh
xvfb-run -a -s '-screen 0 800x600x24 +extension GLX +render -noreset' env LIBGL_ALWAYS_SOFTWARE=1 \
  build/dev/mcr_vehicle_viewer \
  --validate-all \
  --dat extracted/asphalt-duell/datfile.dat \
  --report analysis/raw/mcr06-stage-matrix-textured-v4.json \
  --capture-defaults analysis/raw/mcr05-default-captures
```

The JSON report has one record per model/variant with DAT extent, geometry
parse, mesh/material preparation, vertex/face/palette/texture counts, GPU
buffer creation, draw result, depth-pixel coverage, and any failure reason.
The latest MCR-06 schema version 9 additionally reports geometry,
indexed-texture decode, pixel-format conversion, UV addressing, material
binding, texture application, component-group metadata, generated wheel and
cap geometry/material, GPU draw, visible geometry, integer scanline rendering,
native viewport clipping, and reference comparison separately. It records
completed preview pipeline stages without treating them as compatibility
passes. Selector binding and the captured RGB565 masks are applied; other
display modes, live wheel-angle values, light direction, exact quad
interpolation, and original pixel comparison remain open. `unverified` and
`not_compared` do not count as appearance passes. See the
[MCR-06 evidence note](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).
`--capture-defaults` writes the eight default-variant PPMs; `--capture-all`
writes captures for all 104 pairs. The reports and full-resolution PPMs remain
under ignored `analysis/raw/` and must not be committed. Curated visual sheets
may be attached to the private review PR when explicitly requested; use the
GitHub CLI `--attach` option, and describe them as qualitative evidence.

The batch validator counts a vehicle as visibly rendered only when the depth
buffer has at least 250 covered pixels in the vehicle viewport. This provides
a bounded nonempty-geometry check; it does not establish visual parity. The
CI smoke test uses only a synthetic triangle and no proprietary assets.

## Visual reference status

The isolated Wine workflow directly confirms the picker choices `Micro` and
`Kleinwagen`. A capture after six right-arrow actions displays
`Meloreas. Die Zukunft ist jetzt`, and a capture after seven displays
`Hengst`. Their associations with model rows 6 and 7 follow the click count
and recovered lookup order; neither was read from live process memory. The
full-resolution picker screenshots remain local-only under
`analysis/raw/runtime-traces/mcr03/`. The private MCR-06 review PR has curated
comparisons for the four picker captures, two candidate variants, and the full
104-resource catalog. These are qualitative and do not claim matched-camera
or pixel-level parity.

At the picker scale, the original cars show colored bodies, windows, and
wheels. All 104 native variants have local previews. The MCR-06 v10 crop sheet
compares all four picker thumbnails against row 0, 1, 6, and 7 variant-8 visual
candidates. The picker labels trace to rows 0, 1, 6, and 7; the picker does not
expose the selected DAT ID or variant. The images
show livery and shape resemblance but do not match camera, lighting, scale, or
rasterization. The mode-1 generated wheel geometry and static placements are
traced; the selected runtime mesh binding and live steering/spin values remain
unread. The selector-to-texture binding is traced and implemented. Remaining
fidelity work is to read the selected runtime DAT variant, match the recovered
picker projection and rotation in the viewer, recover lighting and exact quad
rasterization, and establish matched pixel parity. See the current
[MCR-06 appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md).
