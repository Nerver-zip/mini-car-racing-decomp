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
   - All active human and CPU vehicles emit dual toe-out headlights, a gentle near-field bumper
     apron fill, and rear red taillights (intensifying under braking). On destruction,
     headlights extinguish immediately, a decaying fiery orange explosion point light
     illuminates the surrounding track, the dead respawn wait stays dark with zero ghost beams,
     and headlights restore cleanly on respawn. Active nitro boost flames also emit a warm
     exhaust glow.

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
  - **Heightfield raymarch occlusion (`shadowMarch`)**: spotlights march 4/6/8 steps (low /
    medium / high quality) against the G-buffer heightfield, blocking light through solid
    walls, concrete barriers, cliffs, and buildings (`0.09 < excess <= 0.62`) while letting
    ground beams pass cleanly beneath high overhead gantries and overpass decks.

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
w.scene.dynamic_lighting.sky_light = {{-0.55F, 0.50F, 0.67F}, {0.16F, 0.22F, 0.34F}};
w.scene.dynamic_lighting.vehicle_exposure = 1.25F;
w.scene.dynamic_lighting.ground_dynamic_scale = 1.0F;
w.scene.dynamic_lighting.specular_strength = 1.05F;
w.scene.dynamic_lighting.headlight_scale = 1.05F;
```

Track Studio automatically converts every placed scene lamp (`w.scene.lights`) into a dynamic
vehicle-affecting environmental light (with `affects_ground = false` so baked road light pools
are never double-counted) and exports both `<id>.lighting.json` and `<id>.gbuf`. Additional
custom lights (pulsing aviation beacons, buoys, neon billboard spill) can be appended directly
to `w.scene.dynamic_lighting.lights`.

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

### Runtime CLI flags and environment controls

- `--lighting PATH`: explicitly load a `.lighting.json` file for the selected course.
- `--no-lighting` (or `MCR_DYNAMIC_LIGHTING=0`): disable dynamic lighting for A/B comparison.
- `--lighting-quality low|medium|high`: select light budget and shadow-march step count
  (`low`: 24 lights / 4 steps, `medium`: 40 lights / 6 steps, `high`: 64 lights / 8 steps;
  default `high`).
- `--versus-cpu 1-7` and `--versus-seed N`: launch a multi-car Versus grid with CPU opponents
  on any course (including Track Studio custom circuits via zero-link navigation synthesis).

## After Dark circuit adaptations

All five After Dark tracks (`classic06`–`classic10` in
[`tools/classic/night.cpp`](../tools/classic/night.cpp)) were adapted with darker nocturnal
palettes, intentionally unlit road sections/underpasses where headlights are genuinely useful,
and distinct lighting identities:

| Circuit | Theme & lighting palette | Exported lights | G-buffer |
| --- | --- | ---: | --- |
| `classic06` Cable Pass | Alpine moonlight, warm sodium switchback lamps, pulsing red summit beacons, dark hairpin shelves | 40 | `4680x2232` (31.9 MB) |
| `classic07` Tidal Gates | Wet reflective harbor asphalt, cyan dock floodlights, warm amber piers, pulsing red/green buoys, dark central causeway | 33 | `5024x1920` (25.0 MB) |
| `classic08` Knotwork | Dark mountain quarry bowl, warm amber viaduct ring, pulsing silo beacons, glowing billboards, 3 dark underpasses | 33 | `4688x1840` (22.5 MB) |
| `classic09` Timber Crest | Deep nocturnal pine forest, cool mercury-vapor viaduct & sawmill, warm cabin windows, neon billboards, long unlit forest hairpins | 22 | `4072x1736` (20.1 MB) |
| `classic10` Cutter Yard | Cold industrial steel viaduct, pulsing green/red rail signals, warm depot shed, pitch-dark gravel shortcut under piers | 31 | `5056x2008` (26.5 MB) |

All five circuits pass `mcr_classic check` and `tools/classic/check.cmake` across all 8 vehicle
models and alternate branches with 0 crashes, 0.0 s wall contact, 0.0 s air/hops, and 0
overpass defects.

## Performance measurements

Measured with the Release build (`build/release/mcr_race_viewer`) at 1280x720
(`--graphics native,wide,filter`, `MCR_QA_AUTOPILOT=1`, `MCR_QA_FRAME_TIMES=1`, 900 ticks) on
an 8-thread Intel Core i5-1135G7 (2.40 GHz) running headless `xvfb-run` with **Mesa `llvmpipe`
CPU software OpenGL** (`OpenGL 4.6 / llvmpipe, LLVM 23.1.5, 256 bits`):

| Scenario | Quality | Active lights | Median sim tick (ms) | Median draw (ms, llvmpipe) | Ratio vs OFF |
| --- | --- | --- | ---: | ---: | ---: |
| `classic07` 4-car Versus | OFF (`--no-lighting`) | 0 | 1.00 | 247.9 | 1.00x |
| `classic07` 4-car Versus | `low` (24 / 4 steps) | 33 env + 4 cars | 1.09 | 611.8 | 2.47x |
| `classic07` 4-car Versus | `medium` (40 / 6 steps) | 33 env + 4 cars | 1.28 | 801.3 | 3.23x |
| `classic07` 4-car Versus | `high` (64 / 8 steps) | 33 env + 4 cars | 1.02 | 980.6 | 3.95x |
| `classic07` 8-car Versus (worst case) | OFF (`--no-lighting`) | 0 | 4.40 | 398.7 | 1.00x |
| `classic07` 8-car Versus (worst case) | `low` (24 / 4 steps) | 33 env + 8 cars | 4.25 | 948.9 | 2.38x |
| `classic07` 8-car Versus (worst case) | `medium` (40 / 6 steps) | 33 env + 8 cars | 4.68 | 1371.6 | 3.44x |
| `classic07` 8-car Versus (worst case) | `high` (64 / 8 steps) | 33 env + 8 cars | 4.35 | 1680.1 | 4.21x |
| Original A1 daytime (course 0) | default (no sidecar) | 0 | 0.012 | 49.3 | 1.06x (within noise) |
| Original A1 daytime (course 0) | OFF (`--no-lighting`) | 0 | 0.012 | 46.4 | 1.00x |

**Observed takeaways**:
- Simulation tick times are invariant across all quality tiers (dynamic lighting is strictly
  decoupled from physics and simulation determinism).
- Daytime and original courses incur no lighting shader work and produce byte-identical frames
  (`sha256` `9054b408defde666ff2622ab8b80435c4ee0a81554ce8f7e4902562b9164b7ea` on A1 Enhanced).
- Quality tiers scale shader work cleanly (`2.38x` -> `3.44x` -> `4.21x` vs baseline Catmull-Rom
  on `llvmpipe`).
- **Unverified**: Hardware GPU frame times on Linux (Intel Iris Xe / AMD / NVIDIA) and Windows
  were not measured in this headless session because isolated `xvfb-run` runs on `llvmpipe`.

## Limitations and open items

- **Heightfield occlusion scope**: `shadowMarch` tests a single top-surface heightfield per
  map pixel; thin multi-story overhangs or dynamic car-to-car shadow casting are not modeled
  (bridges use `CourseMask` layer separation so ground beams pass cleanly underneath decks
  without bleeding onto upper roads).
- **G-buffer footprint**: Half-resolution `.gbuf` files are 20–32 MB per large circuit on disk
  (`step = 2`). A future `step = 3` or compressed normal quantization pass could shrink package
  size if these circuits are later bundled into an Experimental League computed package.
- **Hardware GPU & Windows verification**: Live interactive play and GPU frame timings on
  native hardware drivers and Windows remain to be measured manually after review.
