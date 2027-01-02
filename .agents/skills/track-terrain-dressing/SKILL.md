---
name: track-terrain-dressing
description: >-
  Dress terrain, road surfaces, markings, barriers, rocks, trees, signage,
  invented advertising hoardings, billboards, landmarks, and night lighting in
  tools/track_studio to match Asphalt Duell's rich visual feel while preserving
  sightlines, lighting, and HUD readability.
---

# Track Terrain & Visual Dressing (Asphalt Duell Feel)

Use this skill when writing or upgrading `dress(Work &w)` in
`tools/track_studio/tracks/NN_name.cpp` so the world feels as dense, readable,
and playful as canonical Asphalt Duell—not a sterile road on a flat textured
plane.

Consult [TRACK-STUDIO.md](../../../docs/TRACK-STUDIO.md),
[kit.hpp](../../../tools/track_studio/kit.hpp),
[props.hpp](../../../tools/track_studio/props.hpp), and
[ORIGINAL-VISUAL-LANGUAGE.md](references/ORIGINAL-VISUAL-LANGUAGE.md). For a
night circuit read [NIGHT-LIGHTING.md](references/NIGHT-LIGHTING.md) first.

## 1. Core Asphalt Duell Visual DNA

Every screenful of a race (`640×460` = `2.3` u across × `4.8` u deep) should
combine **layered terrain relief**, **readable road markings**, **grounded
natural props**, and **playful motorsport dressing** within `2` units of the
road.

### A. Sculpted Terrain & Multi-Scale Ground
- **Shape real relief with `Land`:** Use embankments, berms, cut-ins, hills,
  rocky cliff faces, riverbeds, or basins—not a flat plane.
- **Skip ground under bridges and ramps:** Call `ground.skip(road_name, from, to)`
  under every bridge, overpass, and jump gap so terrain never rises through the
  deck or fills the drop.
- **Layered procedural materials:** Combine height, slope normal (`h.n.z`), and
  multi-scale `fbm`/`cells`/`bump` (e.g., grass transitioning into sandy dirt
  banks and craggy rock on steep slopes, as in `01_saltwind.cpp` and canonical
  `A1`/`C2`).
- **Distinguish rough shoulders visually:** Wherever `extra_left`/`extra_right`
  or `rough` exists, render distinct gravel, sand, or dirt shoulders outside a
  kerb or edge line so players immediately read grip vs. run-off (canonical
  `A5`, `G4`).

- **Keep to what the theme has in the league courses** (`0`–`34`; observed on their whole pictures):
  - *Snow (theme 1):* snow combed in short strokes along its fall, smooth and lilac beside roads and
    lakes, flats with grey-brown bare patches, black rock full of fine snow, navy lakes with white
    dashes, dark railings, boards of sponsors, snowmen. **No trees.** Set pieces: orange-red
    suspension bridge, red brick viaduct, concrete ribs, covered gallery of corrugated steel.
  - *Volcanic (theme 9):* nearly black ground with thin glowing strokes, lava lakes in bowls, dead
    trees, stone walls, green arrow boards. Set pieces: suspension bridge, concrete ribs.
  - Mean colours (sRGB) to check a crop against: snow flats `158 164 182`, combed snow `166 175 197`,
    lake `64 86 130`, snow road `78 83 86`; volcanic flats `49 41 34` with 5–9 % glowing, slopes 21 %,
    lava `206 78 13`. Glowing strokes that fill a third of the ground look like another game.
  - `Ground` in `tools/elements/terrain.hpp` builds both grounds from a list of bowls.

### B. Road Surface, Markings & Paint
- **Weathered asphalt / surface storytelling:** Add tar patches, subtle cracks,
  tyre-wear lines, and bridge expansion seams (`asphalt(...)`, `dirt(...)`, or
  custom `Paint`).
- **Follow canonical marking rules (`mark()` / `lane()` / `guide()`):**
  - Thin centre dashes on straights that merge into a **solid line** through
    sharp bends (`lane()`).
  - Paired curved **lane arrows** centered in each lane on straights before
    sharp turns (`guide()`); optional asphalt distance callouts (`100m`, `50m`)
    on fast highway approaches (observed on canonical `A5`).
  - **Always** use `road_paint()` or `on_road()` so markings have zero shadow
    thickness and never look like raised slabs.
  - Pass `skip` spans for gaps, jumps, crossings, and open `Area` plazas so
    dashes never float over air or cut awkwardly across intersections.
    **Never** add viaduct/bridge `road.level` spans to `Marks::skip` just to
    suppress floating chevron posts—that strips the road's centerline and edge
    lines! Rely on `guide()` skipping elevated `road.level > 0.5` posts while
    `lane()` paints continuous stripes across the deck.
  - **Never leave forks or merges ambiguous:** At every split (`b.leaves`),
    paint clean diverging lane arrows on the approach—never place decorative
    chevrons inside the drivable lane. At every merge (`b.returns`), paint
    incoming merge arrows on **both** converging branches pointing into the
    merged exit plus a pair of straight confirmation arrows just past the
    junction so drivers never enter a blank asphalt trapezoid.
  - Never paint huge floating words across tarmac, and avoid glossy wet-tarmac
    mirroring of overhead signs (`FB-0033`).
- **Interactive pads:** Call `paint_records(w)` so every booster, oil slick,
  glue patch, magma or ice trap, and brake strip is crisp and aligned with its
  physics record.

### C. Invented Advertising, Sponsor Hoardings & Billboards
Trackside motorsport advertising is one of the strongest visual cues in
Asphalt Duell (`A1`, `B3`) and immediately gives a track arcade racing life:

- **100% original fictional brands with graphic identity (never bare text):**
  Never use real trademarks, game franchises, or films—and **never ship plain
  block text on a flat horizontal colour bar**. Pair witty, late-90s arcade
  automotive/consumer brands (`OILCO 99`, `GRIPPA`, `ZAPPER`, `FIZZO!`,
  `KRONOMAT`, `STOP-GT`, `BASSLINE`, `OCTANA`, plus regional/track-themed
  signs) with **procedural graphic emblems and dynamic compositions** drawn in
  the panel shader (spinning 5-spoke tyre, golden oil drop, lightning bolt in
  diamond, retro soda sunburst & wave, stopwatch dial, drilled brake rotor &
  caliper, 7-bar audio equalizer, twin-tongue flame, checkered trims, diagonal
  speed slashes; see `AdTheme` in `kit.hpp`).
- **Trackside sponsor hoardings (low barrier boards):** Line **far-side**
  straights and sweeping outer bends (above red-and-white `kerb()`) with
  UV-mapped `sponsor_hoarding()` panels where the left ~28% carries a crisp
  graphic emblem and the right ~72% carries clean lettering. Always break the
  hoarding run around roadside buildings/landmarks (`length(pt - landmark) <
  1.25F`) so panels never clip a porch or wall. The line is the lower edge of
  the boards: **where a wall or rail stands in front of them, start on top of
  it** (`wall_top` in `night.cpp`), or it hides the lower half of every name.
  A bend too tight for a whole board stays empty; never fill it with blank ones.
- **Freestanding roadside billboards:** Place camera-facing
  (`facing(foot, uv_yaw + pi / 2)`) `billboard()` panels on twin steel/wood
  posts near start straights, hairpins, or hillsides—strictly behind the road,
  clear of elevated viaduct decks, and where `ground.room(p)` exceeds total
  billboard height.
- **Mandatory foreground sightline cone:** Record every placed billboard's
  foot in a list and exclude `scatter()` trees, cacti, palms, and rocks from
  both its footprint (`< 1.25 u`) and its camera-side foreground wedge
  (`to_uv(p - b).y` in `[-2.1, +0.35]`, `|to_uv(p - b).x| < 1.25`) so foliage
  never grows directly in front of a sign.
- **Restraint & scale:** Keep lettering proportional to its board/sign (no
  giant stadium-sized text floating in empty space; see `FB-0006`, `FB-0034`).

### D. Roadside Signs, Rocks, Trees & Landmarks
Explore the full natural and architectural vocabulary the original game uses:

- **Road signs & race furniture:**
  - `start_gantry()` + `start_marks()` (truss arch casting a crisp shadow over
    the grid) and `lamp_row()` for the 4 countdown lamps.
  - `bend_signs()` / `chevron_board()` on the outside of sharp turns where no
    road lies behind.
  - Green/amber highway directional signs (`A5`), traffic-light gantries (`B3`),
    flags (`flag`), cones (`cone`), barrels (`barrel`), hay bales (`hay_bale`),
    tyre stacks (`tyre_wall`).
- **Rocks & geology (`boulder`):** Cluster varied-scale angular rocks along
  slope toes, cliff edges, bends, and banks. Embed bases (`sink = 0.02..0.06`)
  so no rock ever floats on sloped terrain.
- **Trees & vegetation (`broadleaf`, `pine`, `palm`, `cactus`, `tuft`, `foliage`):**
  - Use `scatter()` with natural clumping and mixed sizes/tints (e.g., green +
    warm autumn broadleaf trees as in `A1`/`C2`, or tall saguaro + low barrel
    cacti + scrub tufts as in `A5`/`B3`/`G4`).
  - **Mandatory sightline gate:** Before placing ANY tree, sign, post, or
    building in front of a road, query `ground.room(p)` and clamp height below
    `ground.room(p) - 0.05F` (or skip placement).
- **2–3 memorable set-pieces per track (strict full-footprint clearance):**
  Suspension or stone bridges (whose cables/arches cast rhythmic speed-reading
  shadows across asphalt), tunnel-rib galleries (`G4`), small regional
  buildings (`house`, `tower`), water towers, parked vehicles (`vehicle`),
  spectators (`person`), cranes, or boats.
  - **NEVER let terrain, a concrete slab, or any building/prop encroach on the
    road, kerb, or guard-rail:** Never validate placement using only the single
    center point `land.gap(center)`. For every building, dock slab, terrace,
    tower, or billboard, check a **`3×3` footprint grid** over `[-hx, +hx] ×
    [-hy, +hy]` in the structure's local frame (`land.gap(q) >= 0.50F` and
    `land.room(q) >= top_z` at all 9 points). Keep `land` height smooth around
    tight V-junctions so no embankment or foundation slab overhangs a kerb.

## 2. Barriers & Camera-Side Discipline (`near_side`)

- Every physical wall in `track.walls` **must** have a visible barrier via
  `beside(wall, .06F)`. Never build solid-looking barriers along open edges
  (`open_left`/`open_right`).
- Split wall lines using `split(line, ...)` + `near_side(road, wall, p)`:
  - **Near side** (between road and viewer): low profile (`<= 0.08–0.11`, e.g.,
    low jersey rail, low guard rail, low kerb) so the car is never occluded.
  - **Far side** (away from viewer): kerbs + sponsor hoardings, tyre walls,
    stone walls, wooden fences, or taller scenery.
- On bridges, use thin/open railings so cars on the upper deck do not trigger
  `vanishes above` in `overpasses`.
- **Change the edge along the lap**, as the original does: concrete with a kerb, low
  walls with posts, field stones, open railings on bridges and above deep ground.
  One kind of barrier for a whole lap makes a circuit look cheap. In
  `tools/elements`, `guard_roads` sets railings where the ground falls off, and
  takes a list of stretches for stones.

## 3. Lighting, Shadows & Coverage Bounds

- **Sun direction:** Keep front-right illumination (`sun(s, 24..42, 38..52, ...)`)
  so shadows fall to the left, matching the game's dynamic car shadow.
- **Tame softbox bounce (`Scene::bounce_scale`):** Use `bounce_scale` around
  `0.55–0.60` with tight sun softness (`~0.018–0.020`) and multi-scale `bump()`
  on terrain/asphalt to avoid a washed-out plastic diorama look.
- **Real-world nocturnal lighting (night circuits):** Never leave a night
  circuit as sparse lamps floating in a pitch-black void. Light night worlds
  like real-world venues:
  - **Dense overlapping roadway pools:** Space road `lamp_post()` fixtures at
    `~1.95–2.20 u` (not `3.2+ u`) so warm sodium or cool halide pools overlap
    rhythmically along the asphalt. With dynamic lighting use `2.35–2.75 u` and
    leave chosen bends and underpasses unlit, so that headlights matter.
  - **Illuminated viaduct/bridge decks:** Mount far-side parapet lamp-posts
    along elevated `road.level` spans so bridges glow like real motorways
    instead of cutting dark bands through the map.
  - **Venue high-mast floodlights (`floodlight_tower()`):** Flank start/finish
    grids, harbors, rail yards, quarries, and timber mills with tall floodlight
    masts (with red aviation beacons where realistic).
  - **World-coherent background lights:** Scatter grounded, theme-matched
    light sources across visible surrounding pockets—lit chalets/cabins with
    warm glowing windows on alpine/forest slopes, red/green navigation buoys
    and moored lit boats reflecting across harbor water, silo obstruction
    beacons and vehicle headlights in quarries, and locomotive headlights plus
    red/green railway signal gantries in freight yards. Keep every extra
    structure out of `scatter()` trees (`keep_clear`) and gated by `land.room`.
- **Dynamic lighting (Enhanced night circuits):** Headlights and live beacons
  come from `scene.dynamic_lighting`. Bake the circuit bright enough to drive
  without them and set `ground_exposure` so the renderer dims it. Recipe,
  limits and checks: [NIGHT-LIGHTING.md](references/NIGHT-LIGHTING.md).
- **HUD contrast:** Keep bright/pale ground surfaces at or below **80% grey**
  so the white HUD timer and minimap stay legible.
- **Full visible coverage:** Dress at least `2.5` units beyond roads on the
  sides and front, and `3.5` units behind. Place landmark feet within `1.5`
  units behind the furthest road so players actually see them in-race.
- **No floating/stray road props:** Never put flying objects (birds, drones,
  arches) in front of a road where they look painted on the asphalt (`FB-0016`).

## 4. Visual Verification Loop

After writing `dress(Work &w)`, inspect both composition and close-ups before
running a full build:

```sh
cmake --build --preset release --target mcr_track_studio
build/release/mcr_track_studio obstacles <track>
build/release/mcr_track_studio preview <track> /tmp/<track>_preview.ppm .25 6
build/release/mcr_track_studio crop <track> /tmp/<track>_start.ppm <U> <V> 8
```

Convert `.ppm` outputs to `.png` and **open them with `read_file`** to inspect
the start line, every landmark, every boost ramp/jump, every overpass, and
every sharp bend. Then hand off to
[track-quality-audit](../track-quality-audit/SKILL.md).
