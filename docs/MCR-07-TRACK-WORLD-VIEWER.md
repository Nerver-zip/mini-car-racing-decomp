---
title: "MCR-07 Native Course Viewer"
summary: "Build and operate the partial course-raster viewer across 50 static selector candidates, with a diagnostic free-camera view."
category: guide
status: current
tags:
  - mcr-07
  - viewer
  - course
---

# MCR-07 native course viewer

`mcr_track_viewer` opens on a partial composition of the course tile map. For
course resource 0 at the captured camera `(5143,1925)`, the portable renderer
matches 293,081 of 294,400 RGB565 pixels from one original post-map-render
capture. The remaining 1,319 differences are spread over 67 tile cells and
are concentrated in patterns with nonzero prefix-word counts; their cause is
unresolved. This comparison covers one camera state only.

The viewer also accepts an explicit raster camera. For Liga A stage 2/resource
1, camera `(5751,2261)` reproduces 293,397/294,400 visible RGB565 pixels
(99.659%) from an active-race pre-generic background target; 1,003 pixels
differ and remain unclassified. For stage 3/resource 2, camera `(5914,1463)`
reproduces 294,350/294,400 pixels (99.9830%); 50 pixels differ. Both are
background-only comparisons, not full race-scene matches. The original car,
HUD, and dynamic objects are not part of these pixel comparisons.

The composition uses the course parameter from resource header word 2 and the
RGB565 masks captured from the original 640×480 DirectDraw mode. It does not
query the host display for masks. The viewer also retains the free-camera view
of the decoded elevation grid and indexed triangles. That view's colors,
normals, axes, and projection are diagnostic, and the visible triangle
table's role in the original scene remains unresolved. The viewer accepts all
50 static selector-table candidate IDs (0–39 and 41–50), and a headless capture
was produced for each at the shared default camera. These IDs are not all
established as UI-selectable tracks. Some candidate captures contain black,
unfilled map regions. Resources 0, 1, and 2 now have pixel-level original-raster
comparisons at one observed camera each. Per owner confirmation, each Liga has
five stages. UI and race/read evidence maps Liga A through Liga G stages 1–5
in order to resources 0–4, 5–9, 10–14, 15–19, 20–24, 25–29, and 30–34.
Thirty-five qualitative original/native panels attached to Draft PR #10 show
exactly five stages for each Liga A–G. Repeated selector preview captures show
the same circuit with an animated route highlight; they are not additional
stages.
Four supplemental images show the Liga A stage-3 race viewport, original
pre-generic background, native viewer at `(5914,1463)`, and portable compositor
output. PR #10 remains open and Draft. Liga A stages 2 and 3 miss prominent
road/scenery in the default map views; Liga B stage 1 misses volcanic terrain
and the race gantry, while stages 2–5
show shared road or terrain features. Liga C stages 1–5 show shared road,
terrain, curb, or snow-scene features. Liga D stages 1 and 3 share snow,
stage 2's raster is
mostly unfilled, and stages 4–5 share green terrain, fencing, or road details.
Liga E stages 1–5 share road and terrain features including bridge/railings,
snow/ice, foliage, curbs, and volcanic terrain. Liga F stage 1 misses most of
the original road and stage 5's native raster is mostly unfilled; F stages 2–4
share road or terrain features. Liga G stages 1–5 share road, snow, curb,
volcanic, or desert features. These pairs are not camera-aligned. The live
row/slot fields and categories beyond Liga G remain unverified. Ordinary row 7
candidates 35–39, special-row candidates 41–50, and the strings `Liga I`,
`Liga J`, and `Fun-Strecken` remain uncorrelated; most other candidate IDs
have no original/native comparison.

A bounded active-race capture for Liga A stage 3/resource 2 records the
640×480 target just before generic scene submission. It contains desert
ground, a diagonal road, bridge, start gantry, and cacti; that scene call has
one vehicle-compatible type-0 mesh and no type-1, type-2, type-3, or type-4
nodes in the captured queues. An earlier no-input sample had both tile gates
at `AL=0`, so its target may retain pixels from an earlier frame. A follow-up
movement sample passed both gates and captured bottom/right clipped redraws at
camera `(5914,1463)`. At that same raster camera, the portable renderer
matches 294,350/294,400 visible background pixels. The default candidate-2
view remains a separate, unaligned composition. The match does not cover the
car, HUD, or dynamic objects. See the [camera-aligned course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md#camera-aligned-liga-a-stage-3-background-comparison-2026-11-06).

## Build and run

Use the locally supplied DAT file after checking that its SHA-256 is the
canonical value in [HANDOFF.md](HANDOFF.md):

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_track_viewer
build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat --track 0
```

The viewer defaults to that local path and candidate resource 0. `--track`
accepts candidate IDs 0–39 and 41–50; resource 40 is not in the audited
selector tables. The shared default raster camera is `(5143,1925)`. Use
`--raster-camera X Y` to start at a signed course-raster pixel coordinate and
to keep that camera on reset or candidate changes. The console reports the
selected candidate ID, grid size, vertex and face counts, elevation range, and graphics
driver. Candidate ID does not establish a displayed track name or UI mapping.

## Controls

| Input | Action |
| --- | --- |
| Arrow keys | In raster view, pan by one 16-pixel tile. |
| V | Switch between the course raster and diagnostic free-camera views. |
| R | Reset the active view. |
| W / A / S / D | In diagnostic view, move the free camera. |
| Q / E | In diagnostic view, move down and up. |
| Hold right mouse button | In diagnostic view, turn the camera with mouse movement. |
| Shift | In diagnostic view, move faster while held. |
| 0–9 | Load that candidate ID directly. |
| Comma / period | Load the previous / next candidate, wrapping at either end. |
| F | Toggle wireframe. |
| H | Toggle the height field. |
| M | Toggle the source triangle set. |
| X | Toggle world axes. |
| Escape | Close the viewer. |

The `--diagnostic` option starts in the geometry view. There,
`--camera X Y Z YAW PITCH` sets the starting pose. For example:

```sh
build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 0 --diagnostic --camera 18 -20 13 132 -25
```

## Headless capture

The one-frame capture mode can be run under Xvfb/Mesa and writes a PPM file:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 0 --capture analysis/raw/mcr07/track0-default.ppm
```

Use `--track 41` or `--track 50` to inspect special-table candidates. The
default capture is the partial raster at `(5143,1925)`; add `--diagnostic` to
capture the 3D geometry view. Use `--camera` for an alternate diagnostic view.
For the camera-aligned Liga A stage-2/resource-1 background comparison, capture
resource 1 at `(5751,2261)`:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s '-screen 0 1280x800x24 +extension GLX +render -noreset' \
  build/dev/mcr_track_viewer --dat extracted/asphalt-duell/datfile.dat \
  --track 1 --raster-camera 5751 2261 \
  --capture analysis/raw/mcr07/liga-a-stage2-camera-5751-2261.ppm
```

For Liga A stage 3/resource 2, use `--track 2 --raster-camera 5914 1463`.

Captures belong under ignored `analysis/raw/`; they are not source assets and
should not be committed for PR presentation. A local batch produced raster
captures for all 50 candidates; see the ignored manifest and contact sheet at
`analysis/raw/mcr07/candidate-raster-captures/`. That batch verifies candidate
loading and capture at one shared camera, not original selection, complete map
coverage, or rendering parity. The standalone tile decoder and rasterizer
match one full tile and 99 pixels from one top-left clipped tile; the full
composed course-0 frame has 1,319 pixel differences. See the
[MCR-07 evidence note](../analysis/evidence/MCR-07-COURSE-WORLD.md) for the
runtime correlation, format evidence, and remaining fidelity limits.

With the local canonical archive and runtime-capture directory available, the
optional asset test checks two decoded map cells against their 1,024-byte
original pattern captures:

```sh
build/dev/mcr_course_payload_asset_tests \
  extracted/asphalt-duell/datfile.dat \
  --runtime-capture analysis/raw/runtime-traces/mcr03/followup/20261105T042318Z-2116696
```

The runtime compositor comparison is a separate command. It writes both the
portable PPM and raw RGB565 image under ignored local paths; a successful exit
means it reproduced the recorded course-0 293,081-pixel baseline, with 1,319
known differences remaining:

```sh
build/dev/mcr_course_tile_map_renderer_tests \
  --runtime-compare extracted/asphalt-duell/datfile.dat \
  analysis/raw/runtime-traces/mcr03/followup/20261105T042318Z-2116696 \
  analysis/raw/mcr07/course0-native-replay.ppm
```

Use `--compare-target` for a target-sized camera-aligned background comparison.
It compares the renderer's 640×460 output against the first 460 rows in a
640-pitch, 640×480 RGB565 target, reports the exact pixel count and first
difference, and can write the native PPM:

```sh
build/dev/mcr_course_tile_map_renderer_tests --compare-target \
  extracted/asphalt-duell/datfile.dat 1 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/mcr07-course-render-target.rgb565 \
  5751 2261 \
  analysis/raw/runtime-traces/mcr03/followup/20261106T181734Z-3027156/liga-a-stage2-native-5751-2261.ppm
```

The recorded stage-2 result is 293,397/294,400 exact visible pixels; 1,003
differences remain unresolved. Stage 3/resource 2 at `(5914,1463)` matches
294,350/294,400 pixels, with 50 differences unresolved; see the course-world
evidence for its command and runtime trace.
