---
title: "MCR-07 Native Course Viewer"
summary: "Navigate the 35 verified Liga A-G stages with the native raster, an inferred textured-heightfield preview, direct DAT tile-grid view, and coverage diagnostics."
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
objects. Resources 3-34 start at a DAT-derived navigation view: the viewer
selects the viewport with the most referenced tile cells, breaking ties toward
the map centroid. These starts are not original game cameras. Supplying
`--raster-camera X Y` overrides the starting and reset position for the
selected resource.

Press `O` or pass `--overview` to show the whole course tile map. Each map cell
is colored by the average RGB565 output of its decoded tile; empty pattern
references are magenta, unpopulated cells are gray, and a cyan rectangle marks
the current detail viewport. Click a map cell to center the detail raster on
that tile. This is a source-derived navigation aid, not an original-game
rendering mode or a reconstructed 3D scene.

## Black-region diagnostics

The window title and console report visible map cells, unpopulated cells,
empty pattern references, black pixels produced by valid tiles, black pixels
without tile coverage, and whether the camera viewport lies outside populated
map bounds.
At the three observed A1-A3 cameras, all visible cells have valid pattern
references and black pixels come from valid tiles. A batch check of all 35
viewer starting views found complete tile references: 1,230/1,230 cells for
resources 0-2 and 1,160/1,160 for resources 3-34. No starting view has
unpopulated cells, empty references, or uncovered black pixels. Black pixels
in these views come from valid tile output. A camera moved below the row grid
or beyond all populated columns produces uncovered black pixels and is labeled
outside the map grid. Decoder or compositor errors stop rendering with the
row, column, and resource offset; missing data is not filled with invented
scenery. Coverage at map-derived starts does not establish the original camera
positions for resources 3-34.

## Build and run

Use the local DAT file after checking its SHA-256 against
[HANDOFF.md](HANDOFF.md):

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_track_viewer
build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat --track 0
```

`--track` accepts only verified resources 0-34. `--overview` starts in the
whole-course tile-map view. `--free-camera` opens the decoded 64×64 heightfield
with the RGB565 course tiles projected over it. That centered,
aspect-preserving placement is inferred; it is a navigable visual preview, not
a recovered world transform or claim of original 3D parity. Terrain outside
the projected tile-map footprint is marked slate blue, empty pattern references
remain magenta, and unpopulated map cells remain gray. `T` toggles the tile
texture. It uses 16 pixels per tile when that fits the 16M-pixel bound, then
downsamples each tile to 8, 4, 2, or 1 pixel per side as needed. Unsupported
GPU texture sizes use the per-cell average-color fallback. `--diagnostic` is an
alias for this heightfield view. With the texture on, terrain outside the
projected map is slate blue; turning `T` off returns the elevation-color
heightfield diagnostic. `--source-grid` opens the earlier flat surface in
direct DAT tile-grid coordinates, one world unit per map cell.

The heightfield camera reset maps the center of the raster viewport through
the same inferred projection. For non-square maps, its heading faces across
the shorter projected axis toward the map interior; this navigation heuristic
is not an original camera pose. Coordinate axes start hidden in the textured
preview and `X` toggles them. Resources 0-2 use their observed raster cameras;
resources 3-34 use the tile-coverage navigation starts described above. WASD
moves across the heightfield, Q/E changes altitude, and right-mouse movement
turns the camera. Switching from the free camera back to the raster projects
the camera position through the inverse of that same inferred mapping, so the
raster opens at the corresponding tile-map location. This is navigation
support, not an original 3D camera state. Press `H` to switch between the
source-grid plane and heightfield. Press `M` to enable the indexed course-face
records; they start off because their alignment is not established. The face
table is established on collision and spatial-query paths, so its display does
not establish the original game's road draw path or material. Pass
`--camera X Y Z YAW PITCH` for an explicit camera pose or `--mesh` to start
with the face diagnostic enabled.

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
| O | Toggle the whole-course tile overview. Click a map cell to recenter the detail raster there. |
| R | In raster view, reset to the selected resource's observed camera or tile-coverage navigation start and starting zoom. In free-camera view, reset over its corresponding raster location using the inferred projection. |
| V | Switch between the raster and free camera. |
| Free-camera view: WASD, Q/E | Pan across the heightfield and change camera altitude. |
| Free-camera view: hold right mouse | Turn the camera with mouse movement. |
| Shift | Move faster in free-camera view. |
| F / H / M / X | Toggle wireframe / source-grid or heightfield surface / course-face mesh / axes. |
| T | Toggle decoded source-tile texture on the active map surface. |
| Escape | Close the viewer. |

The raster view remains the camera-aligned two-dimensional background. The
heightfield preview uses decoded terrain samples and source tile textures, but
its tile placement is inferred. Source cells outside that projection are
explicitly marked; no terrain scenery is synthesized to fill them. The direct
source-grid plane is available with `--source-grid` or `H`. A faithful 3D race
environment still needs a verified map-to-world transform and a traceable
static scenery object's source resource, transform, and material/draw path. The
course face table is established on collision and spatial-query paths only. See
the [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).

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
The `--free-camera` flag captures the inferred textured-heightfield preview;
`--source-grid` captures the direct source-grid plane.

Captures and original-game data stay local and ignored. They are not source
assets. The native map comparison commands and original runtime evidence are
recorded in the [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
