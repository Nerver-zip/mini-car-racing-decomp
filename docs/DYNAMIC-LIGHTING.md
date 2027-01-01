---
title: "Dynamic nighttime lighting and vehicle headlights"
summary: "Architecture, G-buffer format, track author configuration guide, After Dark circuit adaptations, performance measurements, and limitations for Enhanced-mode dynamic 3D lighting."
category: guide
status: current
tags:
  - enhanced
  - rendering
  - lighting
  - tracks
  - track-studio
---

# Dynamic nighttime lighting and vehicle headlights

Enhanced mode supports a reusable dynamic 3D lighting system designed for nighttime custom
circuits. It introduces real-time interactions between environmental lights, functional
vehicle headlights, 3D vehicle bodywork, road surfaces, terrain, walls, and existing map
shadows without touching the authoritative race simulation or Classic-mode rendering.

> **Compatibility boundary**: Dynamic lighting is an intentional Enhanced-mode extension.
> Classic mode (640x480) and daytime or original tracks without a `.lighting.json` sidecar
> bypass the dynamic lighting code paths completely and produce byte-identical frames.

## Architecture overview

The system is split cleanly across three layers so portable engine code stays independent of
SDL and OpenGL:

1. **Portable data, culling, and G-buffer I/O (`mcr_hd_art`)**:
   - [`include/mcr/hd/lighting.hpp`](../include/mcr/hd/lighting.hpp) and
     [`src/hd/lighting.cpp`](../src/hd/lighting.cpp) define `TrackLighting`, `SurfaceGbuf`,
     per-model `VehicleLightRig`, and `cull_and_pack_lights()`.
   - Each frame, `cull_and_pack_lights()` projects every static environmental light and dynamic
     vehicle light against the visible viewport frustum, applies optional pulse animation
     (`pulse_hz`, `pulse_depth`), sorts by priority/screen relevance, and packs up to 64 lights
     into a `std140` `GpuLightingBlock` UBO with ground-affecting lights packed first.
2. **OpenGL 3.3 shader pipeline (`mcr_hd_renderer`)**:
   - [`include/mcr/hd/painter.hpp`](../include/mcr/hd/painter.hpp),
     [`src/hd/gl/painter.cpp`](../src/hd/gl/painter.cpp), and
     [`src/hd/gl/shaders.hpp`](../src/hd/gl/shaders.hpp) bind the `LightingBlock` UBO (binding
     0) plus two optional G-buffer textures (`uGbufGeom` on unit 2, `uGbufAlbedo` on unit 3).
   - **Ground shading (`uMode == 0`)**: reconstructs world-space surface position `P` from the
     course map coordinate and G-buffer height `Z`, filters octahedral world normals with a
     depth-aware 4-tap bilateral filter (smoothing asphalt/gravel while keeping cliff and wall
     edges crisp), evaluates distance-attenuated spotlights/point lights with grazing wrap,
     blends true unlit surface albedo so headlights reveal road grain and markings inside dark
     map shadows, and compresses dynamic highlight excess to prevent white-clipping when
     multiple cars overlap.
   - **3D vehicle shading (`uMode == 4`)**: [`src/app/race/hd/models.cpp`](../src/app/race/hd/models.cpp)
     computes crease-angle smoothed (`cos(48 deg)`) world-space vertex normals and world
     positions for each car's body and wheels, passing per-material glossiness (`0.84` textured
     body, `0.72` flat body, `0.55` wheel hub, `0.12` rubber tire). `shadeVehicleDynamic`
     combines hemisphere night ambient, directional moonlight, and per-light diffuse, specular,
     and Fresnel highlights so hood, roof, doors, and rear deck react coherently as cars pass
     under colored streetlights or into another car's beams.
   - **Smoke & additive lamp visuals (`uMode == 3`, `uMode == 11`)**: tire smoke ribbons sample
     nearby dynamic lights, and complementary headlight/taillight lens flares plus subtle
     short-range atmospheric beam mist (`beam_len = 0.85`) fade smoothly by camera view
     direction so front lenses never poke through the windshield when seen from behind.
3. **Race integration (`mcr_native_race_app`)**:
   - [`src/app/race/hd/world.cpp`](../src/app/race/hd/world.cpp) auto-loads
     `<course_stem>.lighting.json` and its `.gbuf` sidecar (falling back to a collision-mesh
     G-buffer via `build_fallback_gbuf()` if `.gbuf` is absent).
   - All active human and CPU vehicles emit dual toe-out headlights, a weak fill light that
     joins the two beams, and rear red taillights (intensifying under braking). On
     destruction, headlights extinguish immediately, a decaying orange explosion light
     illuminates the surrounding track in every kind of race, the respawn wait stays dark, and
     headlights return on respawn. Active nitro boost flames also emit a warm exhaust glow.
   - **Lamps sit on the drawn car.** `vehicle_light_rig()` holds only where each model's paint
     shows its lamps, across and up. The place along the car is where a ray meets the prepared
     body mesh, so a lamp cannot hang above or in front of the bodywork. The lenses are drawn
     with the projection of the car body (`car_point()`), which differs from the race camera.
   - **A dark gap stays before the beams on purpose.** The light on the road starts ahead of
     the lamps and a little above them (`VehicleLightRig::beams` and `fill`), so its pool
     begins a short way in front of the bumper. Only the lenses follow the painted lamps. Keep
     a beam less than 0.10 and the fill less than 0.12 above the road: the rules for banks
     count on it.
   - **The Time Trial ghost has no lamps and takes no light.** It marks an earlier lap and is
     not a car on the road. Rendered three ways on two circuits, a lit ghost faded into the
     dark road and one with lamps looked like an opponent.

## Surface G-buffer format (`MCRGBUF1`)

When Track Studio renders a dynamically lit course (`scene.dynamic_lighting.enabled = true`),
it reuses the primary ray hits already computed during path tracing (zero extra ray tracing)
to export `<track_id>.gbuf`:

- **Header**: 8-byte magic `MCRGBUF1`, `origin_x`, `origin_y`, `map_width`, `map_height`,
  `width`, `height` (half-resolution grid, `step = 2`), `z_min`, `z_max`, plus payload byte
  lengths.
- **Geometry plane (lossless PackBits-style RLE RGBA8)**: `RG` stores octahedral-encoded unit
  world normal; `BA` stores 16-bit normalized height `Z` in `[z_min, z_max]`. Nearest-texel
  reads preserve exact 16-bit height; normals are bilaterally filtered in the fragment shader.
- **Albedo + specularity plane**: sRGB unlit surface albedo encoded as JPEG plus an RLE
  specularity/gloss byte plane (`0..255`), allowing wet asphalt (`classic07`) to shimmer under
  headlights while gravel and forest slopes stay matte.

## Shadow and occlusion integration

- **Illuminating under map shadows**: Track Studio lowers the baked sun-shade threshold from
  `0.3` to `0.04` for dynamically lit courses so bridges, cliffs, and gantries populate
  `CourseMask::shaded`. In the fragment shader, `shadeGroundDynamic` uses the unlit G-buffer
  albedo modulated by fine texture detail, so vehicle headlights illuminate road markings and
  asphalt directly inside dark map shadows. Similarly, `shadeVehicleDynamic` attenuates high
  overhead point lamps above a shaded vehicle (`shade > 0.5`) while allowing ground-layer
  headlights to fully illuminate shaded vehicles.
- **Preventing light leakage**:
  - **Layer separation**: ground-layer (`layer == 0`) headlights are rejected on elevated
    overpass decks (`mask.r > 0.5` and `P.z > light.z + 0.32`), and bridge-layer (`layer == 1`)
    lights are rejected on lower roads beneath viaducts (`P.z < light.z - 0.36`).
  - **Heightfield raymarch occlusion (`shadowMarch`)**: spotlights walk the G-buffer
    heightfield in steps of 0.12 units, so walls, barriers and cliffs (`0.05 < excess <= 0.62`)
    stop light at every quality. The quality only limits the number of steps: 16, 20 and 24
    (low, medium, high) keep that step up to 1.9, 2.4 and 2.9 units from the lamp. Beyond it
    the steps grow and a thin wall can be missed. Surfaces more than 0.62 above the ray count
    as gantries and decks, and beams pass below them.
  - **Banks beside a road under a deck**: the heightfield has the deck there and not the road
    or its wall, so nothing would stop a beam. The lamp's height and direction give the course
    of the hidden road, and what lies below it stays dark. Level ground has 0.05 more room per
    unit of distance, because it may be that road after a dip (Timber Crest needs 0.046). The
    slope comes from places 10 map pixels around, since the grain of a rock would leave hard
    outlines (`levelGround`). The fill light and the glow at a car's tail
    (`road_only`) follow the same rule everywhere, since a short light has no shadow test.

## Track author configuration guide

Future custom tracks can adopt dynamic lighting without modifying the renderer in either of
two ways:

### 1. Track Studio C++ configuration

In a Track Studio circuit's `dress()` function, enable `scene.dynamic_lighting` and set the
track's ambient palette, moonlight key, exposure, and optional extra vehicle-spill or pulsing
lights:

```cpp
w.scene.dynamic_lighting.enabled = true;
w.scene.dynamic_lighting.headlights = true;
w.scene.dynamic_lighting.ambient = {0.10F, 0.13F, 0.19F};
w.scene.dynamic_lighting.shade_ambient = {0.03F, 0.04F, 0.07F};
w.scene.dynamic_lighting.sky_color = {0.16F, 0.22F, 0.34F}; // from the direction of the sun
w.scene.dynamic_lighting.vehicle_exposure = 1.25F;
w.scene.dynamic_lighting.ground_dynamic_scale = 1.0F;
w.scene.dynamic_lighting.specular_strength = 1.05F;
w.scene.dynamic_lighting.headlight_scale = 1.05F;
w.scene.dynamic_lighting.ground_exposure = 0.3F;
```

**Keep the course drivable without this lighting.** It is off with `--no-lighting`, and a
course without its sidecar has none either. So bake the ground bright enough to drive, and set
`ground_exposure` to the share of that brightness that unlit ground keeps while the lighting
runs (0.05 to 4, default 1). Lamp pools, lit windows and signs are not dimmed.

Track Studio automatically converts every placed scene lamp (`w.scene.lights`) into a dynamic
vehicle-affecting environmental light (with `affects_ground = false` so baked road light pools
are never double-counted) and exports both `<id>.lighting.json` and `<id>.gbuf`. Additional
lights can be appended to `w.scene.dynamic_lighting.extra`. A light that is in both lists with
`affects_ground = true` lights the ground twice. `beacon()` in `tools/classic/night.cpp` shows
how to split a pulsing lamp: the steady part is baked, and only the rest is live.

### 2. Standalone `.lighting.json` sidecar (Schema v1)

Place `<course_stem>.lighting.json` next to any `.course` file (or pass `--lighting PATH`):

```json
{
  "schema": 1,
  "enabled": true,
  "headlights": true,
  "ambient": [0.10, 0.13, 0.19],
  "shade_ambient": [0.03, 0.04, 0.07],
  "sky_light": {
    "direction": [-0.55, 0.50, 0.67],
    "color": [0.16, 0.22, 0.34]
  },
  "vehicle_exposure": 1.25,
  "ground_dynamic_scale": 1.0,
  "specular_strength": 1.0,
  "headlight_scale": 1.0,
  "ground_exposure": 1.0,
  "gbuffer": "my_track.gbuf",
  "lights": [
    {
      "type": "point",
      "position": [1.2, -4.5, 1.35],
      "color": [1.0, 0.66, 0.28],
      "intensity": 1.85,
      "range": 4.2,
      "affects_ground": false,
      "affects_vehicles": true,
      "layer": -1,
      "pulse_hz": 0.0,
      "pulse_depth": 0.0,
      "tag": "streetlamp"
    },
    {
      "type": "spot",
      "position": [0.0, 2.0, 1.8],
      "direction": [0.0, 0.3, -0.95],
      "inner_cone_deg": 22.0,
      "outer_cone_deg": 48.0,
      "color": [0.40, 0.85, 1.0],
      "intensity": 2.4,
      "range": 5.5,
      "affects_ground": true,
      "affects_vehicles": true,
      "layer": 0,
      "tag": "floodlight"
    }
  ]
}
```

`gbuffer` is a path relative to the sidecar. Absolute paths, drive letters and `..` are refused.

### Runtime CLI flags and environment controls

- `--lighting PATH`: explicitly load a `.lighting.json` file for the selected course.
- `--no-lighting` (or `MCR_DYNAMIC_LIGHTING=0`): disable dynamic lighting for A/B comparison.
- `--lighting-quality low|medium|high`: select light budget and the most shadow steps
  (`low`: 24 lights / 16 steps, `medium`: 40 lights / 20 steps, `high`: 64 lights / 24 steps;
  default `high`).
- `--versus-cpu 1-7` and `--versus-seed N`: launch a multi-car Versus grid with CPU opponents
  on any course. Track Studio leaves the CPU links of a course empty, so the game links each
  piece of road to the nearest one ahead by distance left, across jumps and along the own arm
  of a fork. Original courses bring their links and are left alone.

## After Dark circuit adaptations

All five After Dark tracks (`classic06`–`classic10` in
[`tools/classic/night.cpp`](../tools/classic/night.cpp)) have darker nocturnal palettes,
unlit road sections and underpasses where headlights are useful, and distinct lighting
identities. They are baked under a brighter moon and dimmed to 27% of it by `ground_exposure`,
so they can also be driven with the lighting off:

| Circuit | Theme & lighting palette | Exported lights | G-buffer |
| --- | --- | ---: | --- |
| `classic06` Cable Pass | Alpine moonlight, warm sodium switchback lamps, three pulsing red summit beacons, dark hairpin shelves | 47 | `4680x2232` (31.9 MB) |
| `classic07` Tidal Gates | Wet reflective harbor asphalt, cyan dock floodlights, warm amber piers, five pulsing red/green buoys, dark central causeway | 33 | `5024x1920` (25.0 MB) |
| `classic08` Knotwork | Dark mountain quarry bowl, warm amber viaduct ring, a pulsing silo beacon, glowing billboards, 3 dark underpasses | 33 | `4688x1840` (22.5 MB) |
| `classic09` Timber Crest | Deep nocturnal pine forest, cool mercury-vapor viaduct & sawmill, warm cabin windows, neon billboards, long unlit forest hairpins | 22 | `4072x1736` (20.1 MB) |
| `classic10` Cutter Yard | Cold industrial steel viaduct, a pulsing green rail signal, warm depot shed, pitch-dark gravel shortcut under piers | 31 | `5056x2008` (26.5 MB) |

All five circuits pass `mcr_classic check` and `tools/classic/check.cmake` across all 8 vehicle
models and alternate branches with 0 crashes, 0.0 s wall contact, 0.0 s air/hops, and 0
overpass defects.

## Performance measurements

Release build at 1280x720 (`--graphics native,wide,filter`, `MCR_QA_AUTOPILOT=1`,
`MCR_QA_FRAME_TIMES=1`, 900 ticks of a Versus race on `classic07`) on an 8-thread Intel Core
i5-1135G7 under headless `xvfb-run` with **Mesa `llvmpipe` software OpenGL**. The four-car rows
are the mean of two runs:

| Cars | Quality | Lights / shadow steps | Median draw (ms, llvmpipe) | Ratio to OFF |
| ---: | --- | --- | ---: | ---: |
| 4 | OFF (`--no-lighting`) | none | 60.6 | 1.0x |
| 4 | `low` | 24 / 16 | 258.2 | 4.3x |
| 4 | `medium` | 40 / 20 | 263.6 | 4.4x |
| 4 | `high` | 64 / 24 | 367.4 | 6.1x |
| 8 | OFF (`--no-lighting`) | none | 83.8 | 1.0x |
| 8 | `low` | 24 / 16 | 481.2 | 5.7x |
| 8 | `medium` | 40 / 20 | 562.1 | 6.7x |
| 8 | `high` | 64 / 24 | 726.0 | 8.7x |

- The median simulation tick is about 0.5 ms with four cars and 1.1 to 1.3 ms with eight, with or
  without lighting. Lighting does not touch the simulation.
- On `low` and `medium` the two headlights of a car share one shadow ray. On `high` each has its
  own.
- Daytime and original courses do no lighting work. A frame of A1 is byte-identical to the base
  branch in Enhanced and in Classic 640x480.
- **Unverified**: frame times on graphics hardware (Linux and Windows). Software rendering says
  how the settings compare, not how fast a real card is.

## Limitations and open items

- **Heightfield occlusion scope**: `shadowMarch` tests a single top-surface heightfield per
  map pixel; thin multi-story overhangs or dynamic car-to-car shadow casting are not modeled
  (bridges use `CourseMask` layer separation so ground beams pass cleanly underneath decks
  without bleeding onto upper roads). The heightfield cannot tell a gantry from a building, so
  a beam that enters a solid where it is more than 0.62 above the ray passes through.
- **G-buffer footprint**: Half-resolution `.gbuf` files are 20–32 MB per large circuit on disk
  (`step = 2`). A future `step = 3` or compressed normal quantization pass could shrink package
  size if these circuits are later bundled into an Experimental League computed package.
- **Hardware GPU & Windows verification**: Live interactive play and GPU frame timings on
  native hardware drivers and Windows remain to be measured manually after review.
