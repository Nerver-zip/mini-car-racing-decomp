---
title: "MCR-07 Native Course Viewer"
summary: "Operate the native raster viewer for the 35 verified Liga A-G stages, including camera navigation and black-region coverage diagnostics."
category: guide
status: current
tags:
  - mcr-07
  - viewer
  - course
---

# MCR-07 native course viewer

`mcr_track_viewer` opens on a partial composition of the original course tile
map. The viewer currently exposes the 35 confirmed stages in Liga A-G: DAT
resources 0-4, 5-9, 10-14, 15-19, 20-24, 25-29, and 30-34, respectively.
Each Liga has five stages. The special campaign Liga H/Moon is outside this
viewer pass.

The first three stages have captured original raster cameras:

| Liga stage | Resource | Camera | Original/native background comparison |
| --- | ---: | ---: | --- |
| A1 | 0 | `(5143,1925)` | 293,081 / 294,400 pixels match; 1,319 differ |
| A2 | 1 | `(5751,2261)` | 293,397 / 294,400 pixels match; 1,003 differ |
| A3 | 2 | `(5914,1463)` | 294,350 / 294,400 pixels match; 50 differ |

These compare only the course background, not the race car, HUD, or dynamic
objects. Resources 3-34 use the marked resource-0 camera fallback until an
original camera is observed. Supplying `--raster-camera X Y` overrides the
starting and reset camera for the selected resource.

## Black-region diagnostics

The window title and console report visible map cells, unpopulated cells,
empty pattern references, black pixels produced by valid tiles, black pixels
without tile coverage, and whether the camera viewport lies outside populated
map bounds.
At the three observed A1-A3 cameras, all visible cells have valid pattern
references and black pixels come from valid tiles. A batch over resources
0-34 at their viewer starting cameras (observed for 0-2, fallback for 3-34)
found unpopulated cells in D2/resource 16 (626 cells) and empty pattern
references in C4/resource 13 (235), D2/resource 16 (129), E1/resource 20
(13), F1/resource 25 (287), and F5/resource 29 (1,057). Their uncovered
black pixels number 52,660, 178,736, 2,624, 62,080, and 254,576 respectively;
these are counted separately from black tile output. The other starting
views have no uncovered black pixels. None of these 35
starting cameras is outside the populated map bounds. A camera moved below
the row grid or beyond all populated columns produces uncovered black pixels
and is labeled outside the map grid. Decoder or
compositor errors stop rendering with the row, column, and resource offset;
missing data is not filled with invented scenery. Resources 3-34 use a
fallback camera, so these coverage results do not establish the original
camera position for those tracks.

## Build and run

Use the local DAT file after checking its SHA-256 against
[HANDOFF.md](HANDOFF.md):

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_track_viewer
build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat --track 0
```

`--track` accepts only verified resources 0-34. `--diagnostic` opens the
separate elevation/triangle inspection view. Its colors and projection remain
diagnostic aids; they are not reconstructed game materials or a complete
three-dimensional course.

## Controls

| Input | Action |
| --- | --- |
| Left-drag | Pan the raster in any direction. |
| Arrow keys | Pan the raster by 16 screen pixels (one tile at 100% zoom). |
| WASD | Pan the raster by 128 screen pixels. |
| Shift + arrows | Pan the raster by 512 screen pixels. |
| Page Up / Page Down | Pan by one viewport height. |
| Mouse wheel or + / - | Zoom from 50% to 400%, keeping the course point at the view center. |
| Comma / period | Browse the previous / next confirmed A-G stage; browsing stops at A1 and G5. |
| 0-9 | Load that resource directly. |
| R | Reset the raster to the selected resource's preset or explicit override and the starting zoom. |
| V | Switch between the raster and diagnostic free-camera views. |
| Diagnostic view: WASD, Q/E | Move the inspection camera. |
| Diagnostic view: hold right mouse | Turn the inspection camera with mouse movement. |
| Shift | Move faster in diagnostic view. |
| F / H / M / X | Toggle wireframe / heightfield / triangle records / axes. |
| Escape | Close the viewer. |

The raster view is a navigable two-dimensional background. A native three-
dimensional race environment remains blocked on identifying a static scenery
object's source resource, transform, and material/draw path. The course face
table is currently connected to collision and spatial-query consumers only.
See the [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).

## Headless raster capture

One-frame captures can run under Xvfb/Mesa and write a PPM file under the
ignored local `analysis/raw/` directory:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  SDL_VIDEODRIVER=x11 xvfb-run -a \
  -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 0 --capture analysis/raw/mcr07/liga-a-stage1.ppm
```

Use `--raster-camera 5655 1925` for a 512-pixel horizontal pan from the A1
preset. Set the starting zoom with `--raster-zoom 2` (allowed range 0.5-4.0).
Use `--track 1 --raster-camera 5751 2261` or
`--track 2 --raster-camera 5914 1463` for the camera-aligned A2/A3 comparisons.
The `--diagnostic` flag captures the inspection geometry instead.

Captures and original-game data stay local and ignored. They are not source
assets. The native map comparison commands and original runtime evidence are
recorded in the [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
