---
title: "Original Asphalt Duell visual language"
summary: "Observed scenery, terrain, signage, advertising hoarding, vegetation, and shadow motifs from canonical Asphalt Duell courses mapped to Track Studio helpers."
category: guide
status: current
tags:
  - tracks
  - visuals
  - scenery
  - asphalt-duell
---

# Original Asphalt Duell visual language

Directly observed in rendered canonical course rasters from `datfile.dat`
(`A1` = DAT 0, `A5` = DAT 4, `B3` = DAT 7, `C2` = DAT 11, `G4` = DAT 33),
mapped to `tools/track_studio` primitives in `kit.hpp` and `props.hpp`.

## Observed Scene Motifs by Theme

| Motif | Observed in original courses | How to build in `tools/track_studio` |
| --- | --- | --- |
| Trackside sponsor hoardings | `A1`: continuous row of colourful fictional-brand boards on far side above red/white kerb | `split()` + `near_side()` → far side gets `kerb()` + segmented `mesh.box()` boards with custom striped/emblem `Paint` + small `letters()` |
| Roadside billboards | `A1`, `B3`: elevated twin-post billboards facing the camera behind straights/bends | `facing(foot, uv_yaw + pi / 2)` after verifying `ground.room(p)` exceeds billboard top |
| Painted lane arrows & distance callouts | `A1`, `A5`, `G4`: paired curved white arrows per lane + `100m`/`50m` markings on highway approaches | `mark()` / `guide()` with `road_paint()`, plus optional flat `letters()` using `on_road()` |
| Highway & corner signs | `A5`: green highway directional signs on roadside posts; sharp-bend chevrons | `bend_signs()` / `chevron_board()` + custom post-mounted panels with `facing()` |
| Traffic-light gantries & start truss | `A1` truss start gantry with lattice shadow; `B3` roadside traffic lights | `start_gantry()`, `start_marks()`, `lamp_row()`, custom cantilevered signal arms |
| Gravel/dirt run-off shoulders | `A5`, `B3`, `G4`: broad textured gravel/sand outer shoulder between red/white kerb and outer fence | `road.extra_left`/`extra_right` + distinct shoulder `Paint` + `kerb()` along asphalt edge and outer `wood_fence()`/`guard_rail()` |
| Rocks, scree & cliff walls | `A1`, `C2`: angular boulders embedded in slopes; steep craggy grey alpine rock faces next to lush grass | `Land` steep-slope normal blend (`smooth(.84F, .7F, h.n.z)`) + clustered `boulder()` sunken `0.02..0.06` |
| Trees, cacti & ground cover | `A1`/`C2`: dense deciduous + conifer trees with green/autumn mix & wildflower tufts; `A5`/`B3`/`G4`: saguaro + barrel cacti + desert scrub | `broadleaf()`, `pine()`, `palm()`, `cactus()`, `tuft()`, `foliage()` placed via `scatter()` gated by `ground.room(p)` |
| Shadow-casting structures | `B3`: orange suspension bridge cables casting striped shadows; `G4`: concrete tunnel-rib arches casting bold diagonal bars | Open overhead ribs/cables well above car clearance (`z > +0.55`) so `obstacles` stays clean while shadows add speed feel |
| Landmarks & human scale | `A5`: adobe hacienda beside ramp bend; `B3`: wooden water tower | `house()`, `tower()`, `vehicle()`, `person()`, `container()`, `crate()`, `barrel()`, `flag()` |

## Fictional Advertising Palette & Patterns

When generating invented sponsor hoardings or billboards, mix 6–8 distinct
**graphic** panel designs along a straight so it reads like a real 1990s
motorsport barrier—never bare text on a flat bar:

- **Panel dimensions:** ~`0.55–0.65` u long × `0.13–0.16` u tall on far-side
  barriers (sunk slightly behind the kerb, breaking cleanly around buildings);
  freestanding billboards ~`0.95–1.08` u wide × `0.42–0.48` u tall on posts
  `0.25–0.40` u high with a tree-free camera sightline wedge in front.
- **Graphic emblems + varied compositions (`AdTheme`):** Dedicate the left
  ~28% of each UV-mapped panel to a recognizable procedural emblem (5-spoke
  tyre, golden oil drop, diamond lightning bolt, sunburst soda bullseye & wave,
  stopwatch dial, drilled brake rotor + red caliper, 7-bar graphic equalizer,
  twin-tongue flame) paired with diagonal speed slashes, checkered ribbons, and
  offset brand wordmarks (`OILCO 99`, `GRIPPA`, `ZAPPER`, `FIZZO!`, `KRONOMAT`,
  `STOP-GT`, `BASSLINE`, `OCTANA`).
- **Keep luminance bounded:** Avoid pure white (`> 0.80`) full-panel fills so
  hoardings stay grounded under direct sunlight and never wash out the HUD.

## Real-World Night Lighting Vocabulary

Night tracks should read like photographed nocturnal venues rather than isolated
dots in a black void:

- **Roadway & viaduct continuity:** `lamp_post()` at `~2.0–2.2 u` spacing plus
  far-side parapet lamps on elevated `road.level` decks and glowing edge studs.
  Circuits with dynamic lighting use `2.35–2.75 u` and planned dark stretches
  ([NIGHT-LIGHTING.md](NIGHT-LIGHTING.md)).
- **High-mast floodlights:** `floodlight_tower()` flanking start/finish grids,
  cargo docks, rail sidings, quarries, and timber yards.
- **Environmental storytelling lights:** Warm glowing windows on hillside
  chalets/forest cabins/yard shacks, red aviation beacons on pylons/silos/cranes,
  red & green navigation buoys and lit workboats reflecting on flat harbor water,
  parked truck/locomotive headlights, and green/red railway signal gantries.
