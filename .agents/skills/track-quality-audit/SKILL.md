---
name: track-quality-audit
description: >-
  Audit and fix Experimental League tracks built with tools/track_studio:
  diagnose continuous engine revving and micro-hops, weird or clipping terrain,
  unnatural road lines, overpass bleed-through, landing jerks, and stuck traps
  using headless physics, overpasses, obstacles, replay, and visual crop checks.
---

# Track Quality Audit & Remediation

Use this skill after creating or modifying a track in
`tools/track_studio/tracks/NN_name.cpp`, or whenever playtesting reports
continuous engine revving, awkward terrain, unnatural road lines, visual
occlusion, landing snaps, or physics glitches.

The classic and After Dark circuits (`classic01` to `classic10`, in
`tools/classic`) take the same commands with `mcr_classic` in place of
`mcr_track_studio`.

Consult [AUDIT-DIAGNOSTICS.md](references/AUDIT-DIAGNOSTICS.md) for the full
symptom-to-fix table, and
[OFF-THE-ROAD-REVIEW.md](../../../analysis/evidence/OFF-THE-ROAD-REVIEW.md) for
historical root causes (`S1`–`S6`).

## 1. Run the Six-Stage Audit Pipeline

Build the studio binary once after each edit:

```sh
cmake --build --preset release --target mcr_track_studio
```

Run these six stages in order—fast geometric checks first, then the full
build, headless 8-car physics and visual crops, and a race against CPU cars
last:

### Stage A — Geometry, Crests & Folded Bends (`plan`)

```sh
build/release/mcr_track_studio plan <track> /tmp/audit_<track>_plan.ppm
```

Fail and fix if **any** of these appear:
- `crest > 0.10` on any road outside intentional jump spans (`track.airs`) —
  **primary cause of continuous engine revving / steering loss**.
- Any `three roads behind each other` (`track.stacks` > 0) — the course format
  supports only 2 layers.
- Any `tight bend ... left inside < 0.12` — inner edge folds over into a
  launch spur.
- Convert `/tmp/audit_<track>_plan.ppm` to PNG and inspect with `read_file`:
  check for unnatural spline kinks, pinched widths, missing walls, or
  checkpoints placed inside crossings/jumps.

### Stage B — Road Obstacles & Clearance (`obstacles`)

```sh
build/release/mcr_track_studio obstacles <track>
```

Must produce **zero lines**. Any hit means solid scenery pokes through or
overhangs a drivable lane (or road paint forgot `road_paint()` / `on_road()`).
A line `hides a car for N units` means that the ground of a higher road covers a
lower one for about a second: lengthen the bridge, move it, or move the drop.

### Stage C — Course Build, Read-Back & Overpass Layers (`build` + `overpasses`)

```sh
build/release/mcr_track_studio build <track> /tmp/audit_out 8
build/release/mcr_track_studio overpasses /tmp/audit_out/<track>.course
```

Check every metric printed:
- `most_faces < 380` (engine query hard limit is 400).
- `unclear pixels` near `0` (investigate any nonzero cluster at crossings).
- `overpasses`: **`shows at 0 of N places below`** (zero bleed-through under
  bridges) and low `vanishes above` (near-side bridge railings not hiding cars
  on top).
- Read-back PSNR healthy (`>= 28 dB`) and minimap clean.

### Stage D — Headless 8-Car Drive, Hops, Snaps & Wild Recovery (`drive`)

```sh
build/release/mcr_track_studio drive <track> extracted/asphalt-duell/datfile.dat /tmp/audit_out
```

Inspect stdout **and** `/tmp/audit_out/<track>.drive.json` for every car
(`0..7`) and every branch:
- **Completion:** `8/8` cars finish on every branch, `0` crashes on clean run.
- **Engine revving / micro-hops (`hops`):** Hard gate `<= 6` hops/lap, target
  **`< 2` hops/lap** outside intentional `track.airs`. Every `(u, v)` printed
  by `hops` is an exact spot where a player will hear the engine howl/rev and
  lose steering!
- **Landing jerks (`landing too high ... by X`):** Zero snaps `> 0.06`.
- **Occlusion (`hidden from u ... v ... for X s`):** Max `<= 1.0 s`; flag any
  occlusion on an open straight or right after the start line (`FB-0028`).
- **Wild recovery (`wild_recovered`):** `2/2` per car per branch — zero
  `STUCK` spots, zero respawn-wreck loops.
- **Health (`health`):** the least share of its health that a car had on the
  clean run. Below `.8` something on the racing line hurts. These drivers plan
  ahead, so also race with `MCR_QA_AUTOPILOT=1 --versus-cpu 1` and
  `MCR_QA_VERSUS_LOG=1` and read `hp`: the autopilot never brakes, like many
  beginners. Losses of 10 are hits against a wall, steps of 2 are hot ground.

If auditing against a human live-review session (`FB-NNNN`), also replay the
recorded drive headlessly:

```sh
python3 analysis/scripts/mcr_track_review.py verify-fix FB-NNNN \
  --course-file /tmp/audit_out/<track>.course --json
```

### Stage E — Visual Inspection (`preview` + full-resolution `crop`)

Never rely on metrics alone—inspect rendered pictures with `read_file`:

```sh
build/release/mcr_track_studio preview <track> /tmp/audit_<track>_preview.ppm .25 6
build/release/mcr_track_studio crop <track> /tmp/audit_<track>_spot.ppm <U> <V> 8
```

Convert `.ppm` to `.png` and **open every image with `read_file`** covering:
1. Whole-map `preview` (silhouette, margin coverage, no black holes or bright
   white HUD-washing areas `> 80%` luminance at top of screen).
2. Full-res `crop` of: the **start line**, **every landmark/building edge
   nearest to a road** (checking that zero terrain, foundation slab, or roof
   corner crosses a guard-rail or kerb—`obstacles` skips `0.26 u` around walls
   and `0.13 u` at road edges!), every **fork AND merge junction** (checking
   unambiguous directional arrows with no clutter inside drivable lanes), every
   **boost ramp / jump takeoff and landing**, every **overpass**, every
   **hairpin**, and every `(u, v)` coordinate flagged by `plan`, `obstacles`,
   `drive`, or user feedback.

### Stage F — CPU Race & Night Lighting

`drive` follows the plan of the track, so it cannot see how CPU opponents find
their way. A Studio course brings no CPU links: the game chooses the next
checkpoint piece from the distance left, and jumps leave a hole there. CPU cars
once turned round at the first jump and stayed, on five of ten circuits, while
`drive` was clean.

Race them with weapons too (`--versus-weapons 7,4 --versus-nitro`), with several
values of `--versus-seed`. A car that stands still for more than 3 s names a
place that `drive` cannot find. On league courses of the original no CPU car
stood longer than 2 s in six such races.

Define `look` from
[NIGHT-LIGHTING.md](../track-terrain-dressing/references/NIGHT-LIGHTING.md#checks),
then race three CPU cars and list the piece of road each one is on:

```sh
MCR_QA_VERSUS_LOG=1 look /tmp/audit_cpu.ppm 2400 --track-id <track> \
  --course-file /tmp/audit_out/<track>.course --versus-cpu 3 --no-lighting |
  sed -nE 's/^versus_state .* id=([0-9]+) .*segment=(-?[0-9]+) .*/\1 \2/p' |
  awk '{r[$1] = r[$1] " " $2} END {for (c in r) print "car " c ":" r[c]}'
```

- There is one reading per second. Every row must rise past **every jump,
  crossing and fork**. Choose the tick so that the last car has passed the last
  jump.
- Normal: `-1` before the start, one odd number at a crossing, a branch with
  its own numbers, and a few equal readings after a crash.
- Stuck: a car that never gets past one number, or goes back again and again.
  Look at the course at that piece and at `link_pieces_by_distance()`.
- For a night circuit also do every check in
  [NIGHT-LIGHTING.md](../track-terrain-dressing/references/NIGHT-LIGHTING.md):
  lights in the file, brightness without the lighting, and pictures with it on
  and off.

## 2. Targeted Audit Checklists for the Three Most Common Defects

### A. Car Continuously Revving / Losing Grip on a Stretch
In Asphalt Duell (`original_physics`), a car rests on one contact point. When
ground drops away faster than gravity, `airborne_flag` flickers on, the engine
howls/revs, and wheels stop steering.

1. Check `plan` crest locations and `drive` `hops` coordinates `(u, v)`.
2. Verify `Path::graded()` is applied to the road (and `Path::joined()` to
   branches). Keep `Grade::keep` strictly to genuine jump ramps—never broad
   hills or climbing turns.
3. Check climbing bends: ensure `Path::graded()` can lean the bend like a plane
   (do not over-constrain `Grade::upright` or `Grade::hold` on steep turns).
4. Check `plan` for folded inner bends (`left inside < 0.12`): widen corner
   radius or add 4–5 true-arc knots.
5. Check multi-piece yards or intersections: merge touching pieces into a
   single `Area` (using `Area::holes` / `Area::reach`) so no face seam drops
   or bounces a car (`FB-0015`).

### B. Weird, Clipping, or Floating Terrain & Scenery
1. **Road buried or bridge filled underneath:** Missing
   `ground.skip(road_name, from, to)` under a bridge, overpass, or jump gap.
2. **Spiky or jagged ground mesh near roads:** Base height function disagrees
   sharply with road `z` or `Land` `margin`/`fade` is too narrow; smooth the
   base function near road corridors or refine `Land::lay` cell size (`0.05–0.06`).
3. **Floating trees, rocks, signs, or buildings on slopes:** Place via
   `ground.frame(p, yaw, scale, sink)` with `sink = 0.02..0.06` so bases embed
   cleanly into sloped ground.
4. **Props hiding the road or floating visually over it:** Gate every prop in
   front of a road with `ground.room(p)` and remove overhead/flying props in
   front of lanes (`FB-0016`).
5. **Near-side barriers hiding the car:** Split walls with `near_side()` and
   cap near-side barrier height to `<= 0.08–0.11`.
6. **Black corners or unrendered terrain margins:** Expand `Land::lay` bounds
   and scenery beyond `2.5` u sides/front and `3.5` u behind roads.
7. **Terrain, foundation slabs, or buildings encroaching on kerbs or walls:**
   `obstacles` intentionally ignores `0.26 u` near `track.walls` and `0.13 u`
   at road borders, so a wide slab/building checked only at its center point can
   jut straight through a guard-rail onto the kerb while passing `obstacles`.
   Always validate a **`3×3` full-footprint grid** (`land.gap >= 0.50F`,
   `land.room >= top_z`) and visually inspect every landmark and V-junction at
   1:1 zoom—terrain or structures invading the road is a hard fail.

### C. Unnatural Road Lines, Markings & Signage
1. **Dashes through tight corners or misaligned centre lines:** Use `mark()` /
   `lane()` so dashes automatically turn solid through bends; fix spline kinks
   so edge lines flow smoothly instead of zigzagging.
2. **Arrows in the middle of turns, missing at merges, or cluttered in forks:**
   Use `guide()` / `lane_arrow()` so arrows sit in pairs on straights before
   sharp bends—never across the centre line or mid-bend. At forks (`b.leaves`),
   keep diverging arrows clean without extra chevrons inside drivable lanes; at
   merges (`b.returns`), paint incoming merge arrows on **both** branches plus
   confirmation exit arrows on the reunited straight.
3. **Markings casting shadows like raised plates:** Material was not wrapped in
   `road_paint()` or `on_road()`.
4. **Lines painted across jumps/gaps OR missing on viaducts/bridges:** Pass
   `Marks::skip` / `Lane::skip` only for true gaps, intersections, and open
   `Area` decks. **Never** add elevated `road.level` viaduct spans to
   `Marks::skip`—that erases centerline and edge stripes across the bridge.
   Suppress only roadside chevron posts on elevated decks inside `guide()`.
5. **Unnatural, clipped, or low-effort signage:** Verify in 1:1 crops that
   billboards and sponsor hoardings have real graphic emblems/stripes (not bare
   text on flat bars), that no tree/rock grows in the foreground sightline of a
   billboard, that hoardings break cleanly around buildings, and that no
   billboard back peeks behind an elevated viaduct (`FB-0033`).
6. **Under-lit nocturnal worlds (night circuits):** Verify in overview and
   bridge/landmark crops that viaduct decks have parapet lamps, road lamps
   overlap smoothly (`~2.0–2.2 u`), start grids and industrial landmarks have
   floodlight towers, and surrounding terrain has grounded world-coherent
   lights (lit windows, beacons, buoys/boats on water, rail signals) rather
   than pitch-black voids. Planned dark stretches are right only on a circuit
   with dynamic lighting, and only if it can also be driven with it off.

## 3. Fix-and-Reverify Loop

1. Fix the root cause in `tools/track_studio/tracks/NN_name.cpp` (never weaken
   a threshold or mask an accidental hop by adding a non-jump stretch to
   `track.airs`!).
2. Re-run **all six stages** (`plan`, `obstacles`, `build` + `overpasses`,
   `drive`, the CPU race) plus updated `crop` PNGs at every fixed `(u, v)`.
3. Report exact before/after numbers (`crest`, `hops/lap`, `snaps`,
   `overpasses`, `wild_recovered`, `most_faces`) and list every PNG inspected.
