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
[ADR-0001](decisions/0001-asphalt-duell-reference.md).

## Controls and status

- Keys `0`–`7` select a model; Page Up/Down cycle through model rows.
- Left/Right select variants `0`–`12`. `D` requests the native default alias
  (`-1`, which resolves to variant 0).
- Drag with the left mouse button to orbit, the right button to pan, and use
  the wheel to zoom. `R` restores automatic bounds framing.
- `W` toggles solid/wireframe; `C` toggles back-face culling; culling starts
  disabled because original winding behavior is not established.
- `T` toggles the texture atlas. `P` toggles grayscale sample bytes and the
  raw-palette-byte preview.
- `M` reloads the selected DAT resource; Escape closes the viewer; `H` prints
  the controls to stdout.

The window title and stdout show the model index/name, variant, DAT ID, vertex
and face counts, triangle/quad counts, texture count, and active diagnostics.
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

Solid shading uses the three face-color bytes in stored order as an RGB
diagnostic value, with neutral gray for an all-zero face color. This byte
ordering is not established as the game's channel order. Ghidra analysis of
the canonical executable confirms that the original loader uses each texture
sample byte to index a four-byte palette word. The texture atlas follows that
index relationship, then displays the low three bytes in stored order as a
diagnostic. The fourth palette byte is retained by the CPU material view but
is not displayed. The grayscale mode shows sample-byte magnitudes without
assigning palette-channel semantics.

The atlas is a separate inspection panel: its thumbnails are not mapped onto
vehicle faces. UV scale/origin, face-to-texture sampling, palette channel
mapping to DirectDraw masks, row orientation, transparency, filtering,
wrapping, and original lighting remain unverified. The original loader also
builds 32-step palette ramps and reduces face-color components to its
pixel-format channel widths; the viewer does not yet reproduce that native
rendering path. See the [MCR-05 evidence note](../analysis/evidence/mcr-05-native-vehicle-renderer.md).

## Repeatable local catalog validation

Run all 104 resources in an isolated virtual X server with software OpenGL:

```sh
xvfb-run -a -s '-screen 0 800x600x24 +extension GLX +render -noreset' env LIBGL_ALWAYS_SOFTWARE=1 \
  build/dev/mcr_vehicle_viewer \
  --validate-all \
  --dat extracted/asphalt-duell/datfile.dat \
  --report analysis/raw/mcr06-vehicle-appearance-validation.json \
  --capture-defaults analysis/raw/mcr05-default-captures
```

The JSON report has one record per model/variant with DAT extent, geometry
parse, mesh/material preparation, vertex/face/palette/texture counts, GPU
buffer creation, draw result, depth-pixel coverage, and any failure reason.
The MCR-06 schema additionally reports geometry, indexed-texture decode, UV,
material-binding, wheel, GPU-draw, visible-geometry, and reference-comparison
statuses separately. At present the renderer mode is still diagnostic face
colors with a separate atlas; `unverified` and `not_compared` do not count as
appearance passes. See the [MCR-06 evidence note](../analysis/evidence/mcr-06-vehicle-appearance.md).
Default-variant PPM captures are written for all eight rows. These reports and
captures remain under ignored `analysis/raw/`; they contain derivatives of
the proprietary vehicle assets and must not be committed or published.

The batch validator counts a vehicle as visibly rendered only when the depth
buffer has at least 250 covered pixels in the vehicle viewport. This provides
a bounded nonempty-geometry check; it does not establish visual parity. The
CI smoke test uses only a synthetic triangle and no proprietary assets.

## Visual reference status

The isolated Wine workflow directly confirms the picker choices `Micro` and
`Kleinwagen`. A capture after six right-arrow actions displays
`Meloreas. Die Zukunft ist jetzt`, and a capture after seven displays
`Hengst`. Their associations with model rows 6 and 7 follow the click count
and recovered lookup order; neither was read from live process memory. These
screenshots are local-only under `analysis/raw/runtime-traces/mcr03/`.

At the picker scale, the original cars show colored bodies, windows, and
wheels. The native raw-geometry views expose the body silhouette and wheel
openings, but the diagnostic materials do not reproduce the original colors
or texture placement; the comparison cameras and scene backgrounds also
differ. Do not treat the thumbnails or solid shader colors as a faithful
reconstruction. The next fidelity work is to trace the palette and face-color
helpers through the DirectDraw draw calls, recover UV and sampling behavior,
and determine whether wheel geometry is assembled outside these DAT meshes.
