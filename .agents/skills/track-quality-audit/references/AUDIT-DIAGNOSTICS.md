---
title: "Track quality audit diagnostics"
summary: "Symptom-to-root-cause remediation matrix and pass/fail thresholds for auditing Experimental League tracks with Track Studio and mcr_review_replay."
category: guide
status: current
tags:
  - tracks
  - audit
  - diagnostics
  - physics
  - visuals
---

# Track quality audit diagnostics

Quick-reference diagnostic table mapping observed gameplay or visual defects to
their exact root cause in `tools/track_studio` and verified remediation.

## Quantitative Pass / Fail Gates

| Check | Tool / Command | Hard Pass Gate | Target Quality Bar |
| --- | --- | --- | --- |
| Non-jump crest curvature | `mcr_track_studio plan` | `<= 0.10` | `<= 0.07` |
| 3-layer camera stacks | `mcr_track_studio plan` | `0` | `0` |
| Folded inner bends | `mcr_track_studio plan` | `0` (`left inside >= 0.12`) | `0` (`>= 0.20`) |
| Road obstacles | `mcr_track_studio obstacles` | `0` hits | `0` hits |
| Faces per physics query | `mcr_track_studio build` | `< 380` (engine cap `400`) | `< 280` |
| Overpass bleed-through | `mcr_track_studio overpasses` | `0` shown below | `0` shown below, minimal vanish above |
| Clean finishes (all cars & branches) | `mcr_track_studio drive` | `8/8` per way, `0` crashes | `8/8`, `0` crashes, `20–60 s` race |
| Unintended micro-hops (revving) | `mcr_track_studio drive` | `<= 6.0` hops/lap | `< 1.5` hops/lap |
| Landing snap lift | `mcr_track_studio drive` / `mcr_review_replay` | `0` snaps `> 0.06` | `0` snaps |
| Continuous occlusion | `mcr_track_studio drive` | `<= 1.0 s` | `<= 0.8 s`, `0 s` on open straights |
| Reckless recovery | `mcr_track_studio drive` | `2/2` per car per way (`0` `STUCK`) | `2/2` |
| CPU cars find the way | `mcr_race_viewer --versus-cpu 3` (Stage F) | Every car passes every jump, crossing and fork | Same with 7 CPU cars |
| Night: mean of the overview without dynamic lighting | `magick ... %[fx:mean*255]` | `>= 22` | `25–48` |

## Symptom → Root Cause → Exact Fix

| Observed Symptom | Likely Root Cause | Exact Fix in Track File |
| --- | --- | --- |
| Engine revs/howls nonstop and steering cuts out on a slope or bend | Road ungraded, crest `> 0.10`, or climbing bend not leaning as a plane (`S1`) | Apply `Path::graded()`; remove non-jump regions from `Grade::keep`; lower `Grade::hold`/`upright` slightly if needed; apply `Path::joined()` on branches |
| Car suddenly bounces up on the inside of a tight hairpin | Inner road edge folds over (`1 / \|bend\| - width / 2 < 0.12`) | Increase bend radius, narrow road locally, or replace sharp corner knot with 4–5 knots on a true arc |
| Car falls through an apparently solid plaza/yard (`FB-0015`) | Separate touching road/area pieces leave a microscopic seam | Merge into one `Area` with `Area::holes` and/or `Area::reach`, or overlap road ends cleanly inside the `Area` |
| Car jerks upward on landing (`landing too high`, `FB-0041`) | Landing lip sits higher than incoming airborne trajectory (`0x40a0a0` snaps `pos_z` to `ground_z`) | Lower landing `z` strictly below takeoff `z`, extend ramp-down landing deck, never put a drop-gap a car can reverse into |
| Car drawn on top of a bridge it drives under (`S2`, `FB-0009`) | Manual layer conflict or 3-layer stack in camera view | Let `Track::arrange()` assign layers automatically; remove 3-road stacks flagged by `plan`; re-check `overpasses` |
| Car vanishes on top of a bridge (`vanishes above`) | Solid tall bridge railing on the near side | Use open/thin or low (`<= 0.08`) near-side railings via `near_side()` |
| Car hidden on an open straight or right after start (`FB-0028`) | Tall barrier, arch, or tree placed on `near_side` without room check | Cap near-side barrier height `<= 0.08–0.11`; gate all front-of-road props with `ground.room(p)`; move start to clear sightline |
| Terrain clips through a bridge, ramp, or jump gap | `Land` lifts ground up to every road unless skipped | Add `ground.skip("road_name", from, to)` spanning the full bridge/ramp/gap |
| Trees, boulders, or signs float on hills | Props placed at `ground.at(p)` with `sink = 0` on sloped ground | Use `ground.frame(p, yaw, scale, sink)` with `sink = 0.02..0.06` |
| Weird spiky terrain or abrupt height cliff beside road | `Land` base function fights road elevation with small `fade` | Align base elevation landmarks near roads (as in `15_spillway.cpp`) and widen `Land` `fade` (`0.6–1.2`) |
| Road markings cast shadows like thick plates (`S4`) | Custom paint material used directly on stripe mesh | Wrap material with `road_paint(scene, ...)` or `on_road(scene, mat)` |
| Road dashes look jagged, paint over gaps, or arrows sit mid-turn | Manual stripe loops, missing `skip` spans, or kinky spline knots | Switch to `mark()` / `lane()` / `guide()`, pass `skip` spans for gaps/plazas/crossings, smooth knots with true arcs |
| Viaduct or bridge deck has no centerline or edge stripes | Elevated `road.level` spans were added to `Marks::skip` to hide floating chevron posts | Remove bridge spans from `Marks::skip`; rely on `guide()` skipping elevated `road.level > 0.5` chevron posts while `lane()` keeps stripes continuous |
| Billboards look like plain text on flat bars, or trees/buildings clip signs | Plain stripe shader without emblem geometry, or `scatter()` / hoarding loop not excluding billboard sightlines & landmarks | Use graphic `AdTheme` emblems in `billboard()`/`sponsor_hoarding()`, exclude `scatter()` from billboard footprints + camera-side sightline wedges, and break hoardings around landmarks |
| Night circuit looks dark/sterile with dark viaducts and sparse lamp dots | Wide lamp spacing (`> 3 u`), `light_road` skipping elevated decks, and no environmental night lights | Tighten lamp spacing to `~2.0–2.2 u`, add parapet lamps on elevated decks, add `floodlight_tower()`s at grids/yards, and place world-coherent background lights (cabins, beacons, harbor buoys/boats, rail signals) |
| Terrain, concrete dock slab, or building corner invades road kerb/guard-rail (passes `obstacles`!) | Large structure placed using only center-point `land.gap(center)` while `obstacles` skips `0.26 u` around walls and `0.13 u` at road edges | Validate full `3×3` rectangular footprint (`[-hx,+hx] × [-hy,+hy]`) against `land.gap >= 0.50F` & `land.room >= top_z`; shift structure cleanly out of tight V-junctions; verify with 1:1 crop |
| Fork or merge junction has confusing or missing signage (blank asphalt trapezoid or chevrons inside lane) | Only `b.leaves` received arrows, `marks.skip` cleared `b.returns`, or gore chevrons sat in the drivable lane | Paint clean diverging arrows at `b.leaves` (no in-lane chevrons), incoming merge arrows on **both** branches at `b.returns`, and confirmation exit arrows on the reunited straight |
| Giant text or weird mirrored letters appear on road (`FB-0033`) | Oversized `letters()` or glossy wet tarmac reflecting an overhead sign | Keep lettering small on physical sign panels; reduce road `mirror` under signs |
| Endless wreck loop after respawn (`FB-0023`) | Folded shoulder spur or respawn line too close to jump (`< 4` u) | Remove folded inside shoulder; add `track.no_lines` `4–6` u before jump lips; ensure `build` `check_returns` passes |
| CPU cars turn round or circle near a jump, while `drive` is clean | The next checkpoint piece is chosen by distance left, and the jump leaves none | Fix the chooser and its test (`link_pieces_by_distance()`), not the track. Compare with a race on a circuit that works |
| Night circuit is almost black with `--no-lighting` | Ground was baked for headlights | Bake a brighter moon and dim it with `ground_exposure` |
| Unlit ground stays pale with the lighting on | Baked brighter than about grey 59, so it counts as a lamp pool | Darken the material, or bake a weaker moon |
| Names on sponsor boards are cut off below | A wall stands in front of them | Start the boards at the top of the wall |
| The map in the corner is too large or covers the lap counter | `route_minimap` is off, or the course was built before its size was limited | Build the course again. Original maps are 69 to 138 pixels, 106 in the median |
| A beacon lights its place twice | The whole lamp is both in `scene.lights` and in `dynamic_lighting.extra` | Bake the steady part, make only the pulse live (`beacon()`) |
| A beacon does not pulse, or is missing | Its landmark had no room and was skipped silently, or it was only baked | Read the pulsing lights out of `<id>.lighting.json`, move the landmark |
| Live light appears behind a wall or on the wrong deck | Point lights cast no shadow | Move it away from the wall, or set its `layer` |
| Dynamic lighting does not start | A sidecar is missing or was refused | Read the `dynamic_lighting=` line of the viewer. Keep `.course`, `.lighting.json` and `.gbuf` together |
| Slow car cannot clear a boost ramp | Gap/slope calibrated only for boosted or fast cars | Ensure slowest car (`2.1` u/s) can clear or safely traverse; verify all 8 cars in `drive` |
