---
title: "MCR-07 Native Course Viewer"
summary: "Navigate the 35 verified Liga A-G stages with the native raster, inferred course-textured heightfield and DAT face surfaces, direct DAT tile-grid view, and coverage diagnostics."
category: guide
status: current
tags:
  - mcr-07
  - viewer
  - course
---

# MCR-07 native course viewer

`mcr_track_viewer` opens in the camera-aligned raster composed from decoded DAT
tiles. Resources A1-A3 use their observed camera states; other verified stages
use their tile-coverage navigation start. The raster supports pan, zoom, and
whole-course navigation. Press `V` to switch to the inferred low-angle
terrain-following view, textured with source tiles, where the indexed DAT
course-face surface is visible by default. Its texture uses the inferred
face-to-road fit when available. Press `M` to hide or show that surface, and
`G` to switch to the higher survey view. `--free-camera` starts in the survey,
`--low-view` starts in the lower 3D view, and `--raster-view` explicitly starts
in the raster. The viewer exposes the 35 confirmed stages in Liga A-G: DAT
resources 0-4, 5-9, 10-14,
15-19, 20-24, 25-29, and 30-34, respectively. Each Liga has five stages. The
special campaign Liga H/Moon is outside this viewer pass.

Press `K` to open an on-window 7-by-5 stage selector. Each button directly
loads its confirmed Liga A-G stage; `--stage-selector` starts with the panel
open.

The first three stages have captured original raster cameras:

| Liga stage | Resource | Camera | Original/native background comparison |
| --- | ---: | ---: | --- |
| A1 | 0 | `(5143,1925)` | 294,400 / 294,400 background pixels match |
| A2 | 1 | `(5751,2261)` | 294,400 / 294,400 background pixels match |
| A3 | 2 | `(5914,1463)` | 294,400 / 294,400 background pixels match |

These compare only the course background, not the race car, HUD, or dynamic
objects. Resources 3-34 start at a DAT-derived navigation view: the viewer
selects the viewport with the most referenced tile cells, breaking ties toward
the map centroid. These starts are not original game cameras. Supplying
`--raster-camera X Y` overrides the starting and reset position for the
selected resource.

Press `O` or pass `--overview` to show the whole course tile map using decoded
RGB565 tile pixels. Each map cell keeps up to 16×16 source pixels; large maps
downsample to 8×8, 4×4, 2×2, or 1×1 pixels per cell to stay within the bounded
texture size. Empty pattern references are magenta, unpopulated cells are gray,
and a cyan outline marks the current detail viewport. Click a map cell to center
the detail raster on that tile. This is a source-derived navigation aid, not an
original-game rendering mode or a reconstructed 3D scene.

## Black-region diagnostics

The window title and console report visible map cells, unpopulated cells,
empty pattern references, black pixels produced by valid tiles, black pixels
without tile coverage, and whether the camera viewport lies outside populated
map bounds.
In detail raster view, press `B` to mark empty pattern references magenta and
unpopulated or off-grid cells gray; valid tile pixels, including legitimate
black pixels, remain unchanged. Pass `--coverage-overlay` to start with these
markers on. The overlay only changes the diagnostic display.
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

`--track` accepts only verified resources 0-34. The default is the
camera-aligned course raster; press `V` to switch to the inferred textured
low-angle course view. `--raster-view` explicitly selects the raster, while
`--overview` starts in its whole-course tile-map view. `--raster-camera` and
`--raster-zoom` also select raster startup. `--coverage-overlay` starts with
raster coverage markers visible. `--free-camera` starts in the higher
survey preset; `--low-view` starts in low-angle mode. `--mesh` and `--no-mesh`
start in the 3D view with or without the face mesh. Press `G` there to toggle
between low-angle and survey presets; reset and track browsing retain the
selected preset. The low-angle pose is an inferred viewer camera, not a
recovered game camera. The viewer fits an affine transform between
the indexed course faces and near-neutral road pixels in the tile image. It
tries narrow, medium, and broad color masks in that order and uses the first
fit with F1 at least 0.30; otherwise it falls back to centered,
aspect-preserving placement. The score measures mask overlap only. This
registration makes the original-looking road and terrain navigable, but does
not recover the original engine UV transform or establish that the face table
is used by the original draw path. A one-cell coverage mask renders empty or
unpopulated cells and areas outside the mapped tile image slate blue on the 3D
surfaces. Raster and source-grid diagnostics retain magenta empty-reference
cells and gray unpopulated cells; the mini-map keeps those markers visible.
`T` toggles the tile texture.
The heightfield mesh now interpolates each source cell bilinearly and renders
it with four subdivisions per axis. This smooths the recovered terrain-query
surface for navigation; it does not establish the original game's draw
tessellation.
It uses 16 pixels per tile when that fits the 16M-pixel bound, then downsamples
each tile to 8, 4, 2, or 1 pixel per side as needed. Unsupported GPU texture
sizes use the per-cell average-color fallback. `--diagnostic` is an alias for
this heightfield view; turning `T` off returns the elevation-color diagnostic.
`--source-grid` opens the earlier flat surface in direct DAT tile-grid
coordinates, one world unit per map cell. `M` toggles the indexed course-face
surface over the heightfield. When the face-to-road fit passes F1 0.30 and the
decoded texture is available, the surface samples the source tile map through
that inferred projection. Tracks without an accepted fit or decoded texture
keep the orange diagnostic faces. This visual registration does not recover
original UVs or establish an original face-mesh draw path. The face surface is
visible by default; pass `--no-mesh` to start with the heightfield alone.

Captured native fits scored 0.731 for A1/resource 0, 0.775 for A3/resource 2,
and 0.527 for G5/resource 34. The broader masks also fit resources 13, 15, 17,
21, 23, 25, 26, 31, and 32, previously below threshold. Their F1 scores range
from 0.370 to 0.502; all 35 verified A-G resources now have an accepted
inferred registration. F1 is not evidence of the original engine UV transform.
A low score or missing face/map data still leaves the centered fallback active.

The heightfield camera reset maps the center of the raster viewport through
the fitted projection when available, then uses its inverse to return to the
matching raster location. Reset clearance is measured from the higher of the
heightfield and the visible DAT face surface. Otherwise it uses the prior
inferred projection.
The free-camera view includes a live mini-map built from the decoded average
tile colors. Its marker follows the camera through the same inferred
world-to-raster mapping and disappears outside the populated tile-map bounds;
press `N` to hide or restore it. In heightfield view, click a populated tile
with a valid heightfield projection to move the free camera there. Left-click
the visible surface to intersect its rendered triangles and move the camera
above the nearest hit. The picker considers DAT course faces while they are
visible (the default) as well as the heightfield. Clearance is 8 units in
survey mode or 2.5 units in low-angle mode. This is a native viewer control.
Unmapped mini-map
cells leave the camera unchanged. In the direct source-grid view, mini-map
clicks can select any cell on the map plane. The mini-map is a navigation aid.
When nearby visible DAT face triangles define a stable local direction, reset
faces the camera along that course segment. Otherwise it falls back to the
shorter raster axis toward the map interior. This navigation heuristic is not
an original camera pose.
Coordinate axes start hidden in the textured preview and `X` toggles them.
Resources 0-2 use their observed raster cameras; resources 3-34 use the
tile-coverage navigation starts described above. WASD moves across the
heightfield, Q/E changes altitude, and right-mouse movement turns the camera.
In low-angle mode WASD follows the rendered heightfield triangles and visible
DAT course faces, keeping at least 2.5 world units of clearance; Q/E adjusts it.
These are native preview navigation controls. Press `H` to switch between the
source-grid plane and heightfield. Press `M` to toggle the DAT face surface,
which is visible at startup; a passing fit applies decoded tile texture, while
a fallback track keeps the orange diagnostic faces. Pass
`--camera X Y Z YAW PITCH` for an explicit camera pose or `--no-mesh` to start
with the face surface hidden. The
explicit pose takes precedence over the automatic presets; `G` is disabled for
that run.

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
| K | Toggle the clickable 7-by-5 Liga A-G stage selector; click a stage button to load it. |
| O | Toggle the whole-course tile overview. Click a map cell to recenter the detail raster there. |
| B | In detail raster view, mark empty references magenta and unpopulated/off-grid cells gray; valid tile pixels stay unchanged. |
| R | In raster view, reset to the selected resource's observed camera or tile-coverage navigation start and starting zoom. In free-camera view, reset over its corresponding raster location using the inferred projection. |
| V | Switch between the raster and free camera. |
| G | In heightfield view, toggle the survey and low-angle terrain-following presets. |
| N / click the mini-map | Show or hide the live course mini-map; select a projectable populated tile in heightfield view or any tile in source-grid view. |
| Free-camera view: left-click visible surface | Move above the nearest hit on the heightfield, or on the DAT course-face surface while it is visible; preserve camera yaw and pitch. |
| Free-camera view: WASD, Q/E | Move across the heightfield and change altitude; low-angle mode follows the rendered surface, including DAT course faces while visible, and keeps at least 2.5 world units of clearance. |
| Free-camera view: hold right mouse | Turn the camera with mouse movement. |
| Shift | Move faster in free-camera view. |
| F / H / M / X | Toggle wireframe / source-grid or heightfield / DAT course-face surface (visible by default) / axes. |
| T | Toggle decoded source-tile texture on the active map surface. |
| Escape | Close the viewer. |

The raster view remains the camera-aligned two-dimensional background. The
heightfield preview uses decoded terrain samples and source tile textures,
placed with the inferred face-to-road registration when its score passes the
threshold. The DAT face surface is visible by default and uses decoded tile
texture on tracks with an accepted fit; `M` toggles it and `--no-mesh` starts
with it hidden. The face table is established on collision and spatial-query paths;
the texture overlay does not establish the original game's mesh draw path or
materials. Source cells outside the texture are explicitly marked; no scenery
is synthesized to fill them. The direct source-grid plane is available with
`--source-grid` or `H`. One A1 snapshot at the generic scene-array call site
contained the selected vehicle renderer in type 0 and empty types 1–4. This is
one sampled frame and does not establish whether scenery is submitted elsewhere
or in other frames. The next 3D fidelity step is to recover the DAT
tile-to-world/camera transform. See the
[course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).

## Headless raster capture

One-frame captures can run under Xvfb/Mesa and write a PPM file under the
ignored local `analysis/raw/` directory:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  SDL_VIDEODRIVER=x11 xvfb-run -a \
  -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 0 --raster-view --capture analysis/raw/mcr07/liga-a-stage1.ppm
```

Use `--raster-camera 5655 1925` for a 512-pixel horizontal pan from the A1
preset. Set the starting zoom with `--raster-zoom 2` (allowed range 0.5-4.0).
Use `--track 1 --raster-camera 5751 2261` or
`--track 2 --raster-camera 5914 1463` for the camera-aligned A2/A3 comparisons.
The `--free-camera` flag captures the inferred textured-heightfield preview
with the DAT face surface visible by default; add `--no-mesh` for the
heightfield alone. `--source-grid` captures the direct source-grid plane.

Captures and original-game data stay local and ignored. They are not source
assets. The native map comparison commands and original runtime evidence are
recorded in the [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
