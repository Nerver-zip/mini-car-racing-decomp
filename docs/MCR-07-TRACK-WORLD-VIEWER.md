---
title: "MCR-07 Native Course Viewer"
summary: "Build and operate the diagnostic SDL3/OpenGL free-camera viewer for course resources 0, 1, and 2 while the original tile-raster renderer is being ported."
category: guide
status: current
tags:
  - mcr-07
  - viewer
  - course
---

# MCR-07 native course viewer

`mcr_track_viewer` currently renders the height-field and indexed-triangle
prefix decoded from an Asphalt Duell course-associated DAT resource. Colors,
generated normals, axes, and camera projection are diagnostic. The original
course background is traced to a separate compressed tile-raster path, but
that renderer has not yet been integrated into this viewer. The visible
triangle table is spatial geometry from the course resource; its full role in
the original scene remains unresolved. This viewer does not yet show a
recognizable native reconstruction of the original race environment.

## Build and run

Use the locally supplied DAT file after checking that its SHA-256 is the
canonical value in [HANDOFF.md](HANDOFF.md):

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_track_viewer
build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat --track 0
```

The viewer defaults to that local path and resource 0. It can load resources
0, 1, and 2. Press the matching number key to change the diagnostic resource while the
viewer is open. The title and console report show the selected resource, grid
size, vertex and face counts, elevation range, and graphics driver.

## Controls

| Input | Action |
| --- | --- |
| W / A / S / D | Move forward, left, backward, and right. |
| Q / E | Move down and up. |
| Hold right mouse button | Turn the camera with mouse movement. |
| Shift | Move faster while held. |
| R | Reset the camera pose. |
| 0, 1, 2 | Load the matching course resource. |
| F | Toggle wireframe. |
| H | Toggle the height field. |
| M | Toggle the source triangle set. |
| X | Toggle world axes. |
| Escape | Close the viewer. |

The `--camera X Y Z YAW PITCH` option sets the starting pose. For example:

```sh
build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 0 --camera 18 -20 13 132 -25
```

## Headless capture

The one-frame capture mode can be run under Xvfb/Mesa and writes a PPM file:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 0 --capture analysis/raw/mcr07/track0-default.ppm
```

Use `--track 1` or `--track 2` for the other observed course resources. Use
`--camera` to produce an alternate view. Captures belong under ignored
`analysis/raw/`; they are not source assets and should not be committed for
PR presentation. The separate pattern decoder is a core-format stage only; it
does not render the captured course background. See the
[MCR-07 evidence note](../analysis/evidence/MCR-07-COURSE-WORLD.md) for the
original runtime correlation, format evidence, and fidelity limits.
