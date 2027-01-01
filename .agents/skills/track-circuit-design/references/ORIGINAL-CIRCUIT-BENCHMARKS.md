---
title: "Original Asphalt Duell circuit benchmarks"
summary: "Observed geometry, elevation, shoulder, overpass, and boost-ramp measurements from the 35 canonical Asphalt Duell league courses (DAT 0-34)."
category: evidence
status: current
tags:
  - tracks
  - benchmarks
  - asphalt-duell
  - experimental-league
---

# Original Asphalt Duell circuit benchmarks

Measured directly from canonical `datfile.dat`
(`SHA-256 0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`),
resources `0..34` (Leagues A–G, five stages per league). Use these observed
ranges when tuning `tools/track_studio` layouts so custom tracks match the feel
and challenge curve of the original game.

## Summary across all 35 canonical league courses

| Property | Observed across DAT 0–34 | Takeaway for `track_studio` |
| --- | --- | --- |
| Road width (median) | `1.00` u on 31/35 courses (`1.11–1.38` on 4) | Keep standard lanes `0.95–1.15`; avoid `1.6+` highways |
| Estimated lap length | `38–150` u (A: `40–71`, B–D: `59–132`, E–G: `63–150`) | Aim `55–120` u for 1-lap or `45–70` u for 2–3 laps |
| Elevation changes | 32/35 courses have non-flat elevation | Avoid flat pancakes; shape deliberate hills and drops |
| Typical max slope | `0.17` (3 courses) or `0.33` (29 courses) | Crisp engineered ramps up to `0.30–0.33` with smooth transitions |
| Peak height span (`z_max - z_min`) | `0.25–1.25` typical; `2.50–5.00` on alpine/canyon (`B4`, `C2`, `C4`, `D5`, `F1`) | Scale vertical drama with theme and difficulty |
| Overpasses (`layer > 0`) | 15/35 courses (43%) | Overpasses are a core Asphalt Duell signature |
| Rough/off-road area (`flags & 1`) | 26/35 courses (74%), typically `5%–33%` of drivable area | Use `extra_left`/`extra_right` gravel shoulders on hairpins |
| Boosters (`type 3`) | Present on 10/35 courses (`A5`, `B3`, `D1`, `D5`, `E1`, `E4`, `F5`, `G1`, `G5` + `H1/H4/H5`) | Often placed in V-clusters on ramps or elevated straights |
| Road hazards | `oil` (6), `glue` (5), `water` (3), `brake` (3), `mine` (7) | Combine selectively to create lane-choice tension |

## League A Stage 5 (`DAT 4`) — Boost Ramp Case Study

Observed geometry and interactive records on League A Stage 5 (`DAT 4`, theme 4,
median width `1.00`, ~`59` u lap, `z` in `[0.00, 0.50]`, 8% rough run-off area,
overpass crossing):

1. **Ramp-face boost cluster (3 green boosters, V-chevron):**
   - `pos = (4.16, 2.16, 0.30)`, `dir = (-1.00, 0.00, 0.33)`
   - `pos = (4.16, 1.66, 0.30)`, `dir = (-1.00, 0.00, 0.33)`
   - `pos = (3.96, 1.91, 0.37)`, `dir = (-1.00, 0.00, 0.33)`
   - Sits directly on a smooth quadratic ramp (`z: 0 → 0.50`, max slope `0.33`)
     launching the car onto the upper level.
2. **Upper-deck boost cluster (3 green boosters, V-chevron):**
   - `pos = (0.11, 2.11, 0.50)`, `dir = (0.00, -1.00, 0.00)`
   - `pos = (0.36, 2.01, 0.50)`, `dir = (0.00, -1.00, 0.00)`
   - `pos = (-0.14, 2.21, 0.50)`, `dir = (0.00, -1.00, 0.00)`
   - Sits along the straight overpass deck (`z = 0.50`) feeding into a long
     sweeping descent and a wide hairpin bordered by a gravel run-off shoulder.
3. **Why it feels good:** The player gets a clean visual sightline into the
   ramp, an unmistakable green-arrow speed surge up to the elevated deck, a
   second surge over the bridge crossing their own lower track, and a
   forgiving-but-slow outer gravel shoulder at the braking zone afterward.

## Other Notable Original Archetypes

| Stage | Theme | Key gameplay hooks observed |
| --- | --- | --- |
| `A1` | 2 (grass/circuit) | Fast intro circuit (`~41` u), crisp bends, sponsor-lined start straight |
| `A5` | 4 (desert/highway) | Boost ramp up to overpass + bridge boosters + gravel hairpin run-off |
| `B3` | 4 (desert/bridge) | Split fork with `boost` vs `brake`, `oil` + `glue`, suspension bridge, overpass |
| `B4` / `C2` | 7 (alpine/mountain) | Steep mountain switchbacks (`z` span `3.5–3.75`), rocky cliffs, `15%` shoulders |
| `D5` | 7 (mountain/ramp) | `z` up to `5.00` with 4 boosters on the climb |
| `E5` / `G1` | 9 (volcanic) | Lava/water hazards (`2–8` puddles) + burning rough shoulders |
| `F1` | 1 (canyon/military) | Deep elevation (`-1.75..1.50`), overpass, 5 off-line mines |
| `G4` | 4 (desert/gallery) | Wide `1.38` road with `33%` gravel shoulder, rib-arch gallery, `oil` + `glue` |
| `G5` | 7 (grand finale) | Longest original circuit (`~150` u), 7 checkpoints, overpasses, 3 ramp boosters |
