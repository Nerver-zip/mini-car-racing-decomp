---
name: track-circuit-design
description: >-
  Design Asphalt Duell-authentic circuits in tools/track_studio: corner
  variety, elevation profiles, League A Stage 5-style boost ramps, off-road
  shoulders, hazards, overpasses, difficulty tiers, and anti-oval quality gates
  before dressing a track.
---

# Track Circuit Design (Asphalt Duell Feel)

Use this skill when designing a new Experimental League track layout
(`layout(Work &w)` in `tools/track_studio/tracks/NN_name.cpp`) or reworking an
existing track that feels too easy, flat, wide, or oval-like.

Read [TRACK-STUDIO.md](../../../docs/TRACK-STUDIO.md) for engine limits and
[ORIGINAL-CIRCUIT-BENCHMARKS.md](references/ORIGINAL-CIRCUIT-BENCHMARKS.md) for
measured reference data from the 35 canonical Asphalt Duell circuits
(`DAT 0..34`).

## 1. Anti-Oval & Driving-Engagement Gate

Reject and redesign any candidate circuit that fails **any** of these checks:

1. **No simple ovals or loops:** Require **at least 6 distinct corners per lap**
   with **both left and right turns** (never predominantly one direction).
2. **Mixed corner radii (minimum 3 archetypes per lap):** Combine at least three
   of: fast sweeper (`r >= 2.0`), medium technical bend (`r = 1.0..1.6`), tight
   corner or hairpin (`r = 0.6..0.95`), and S-bend / chicane reversal.
3. **Real braking / throttle-modulation zones:** At least two spots per lap
   where fast cars (car 8) must lift, brake, or pick a tight apex rather than
   holding full throttle blindly.
4. **Purposeful road width:** Original Asphalt Duell tracks average **`1.00`
   unit** wide (`0.95..1.15`). Do **not** default to wide `1.5+` ribbons that
   erase cornering challenge; widen (`1.20..1.45`) only locally for jump
   landings, high-speed sweeps, or splits.
5. **Deliberate verticality or structural feature:** 32 of 35 original courses
   feature climbs, drops, ramps, or overpasses (15 of 35 have overpasses).
   Include meaningful elevation, a crossing, a jump/boost ramp, or a split
   route—never a flat constant-radius ring.
6. **Distinct minimap silhouette:** The route outline must read immediately at
   small scale and not resemble an existing track in
   [EXPERIMENTAL-LEAGUE.md](../../../docs/EXPERIMENTAL-LEAGUE.md).

## 2. Corner Cadence, Shoulders, and Layout Craft

- **Build rhythm in sectors:** Alternate high-speed stretches with technical
  sequences (for example: launch straight → sweeping turn → boost ramp or
  overpass → braking hairpin with rough run-off → flowing S-section → chicane
  → final drive to the line).
- **Knot discipline:** Use 4–5 knots along a true arc for tight bends and keep
  bends nearly level. Keep inner clearance `1 / |bend| - width / 2 >= 0.12` so
  the inner mesh never folds into a launch spur (`plan` flags violations).
- **Off-road shoulders (`extra_left` / `extra_right` + `rough`):** 26 of 35
  original circuits have 5%–33% rough shoulders beside hairpins and fast bends.
  Use outer gravel/dirt run-offs and occasional inside apex cuts to reward
  precision instead of lining every meter with rigid walls—but never let a
  shoulder fold on the inside of a tight bend (see `FB-0023` in
  [OFF-THE-ROAD-REVIEW.md](../../../analysis/evidence/OFF-THE-ROAD-REVIEW.md)).
- **Volcanic shoulders burn (theme 9):** every contact takes 2 health, lifts the
  car and turns it. Keep them at `.05–.095` wide: on Obsidian Braid `.11` wrecked
  the QA autopilot within two laps, and `.085` left it most of its health.
- **Forks:** where a branch leaves or joins, its shoulder must not lie in the
  lane of the main road. `fork()` in `tools/elements/course.cpp` cuts it there;
  do not cut further, or the nose between the roads becomes a knife edge.
- **Boosters need a straight behind them:** a boosted car drives `5.5` and cannot turn in. Leave at
  least `3.5` units before the next bend. On Firn Meadow three rows of boosters between bends cost the
  fastest car half of its health in the lane; one row before a straight cost nothing.
- **Boosters on a descent throw a car up:** they multiply its forward speed, while it still falls as
  slowly as before. Keep the road level or rising for three units behind them.
- **Landings:** trace the fastest car. It must touch down on a slope or on a long level road, bounce
  once, and still have a unit of straight road before it turns in.
- **Ramps (`Bend` in `tools/elements/course.hpp`):** a car at speed `v` leaves every crest that bends
  sharper than `3 / v²` and falls `1.5 t²`. `drop`, `roll` and `leap` use that on purpose; `even` and
  `soft` avoid it. A hump for flying needs a steep upper end and a landing slope, not an open gap:
  the original always keeps a road below the flight.
- **One signature for each circuit:** in a collection, give every circuit one feature of the original
  that no other one has (spiral, rollers, humps over the road, three steps, a braid), and check in the
  driving data that it shows, as flights, speed or time. Ten plans with one radius and one silhouette
  play alike, whatever their scenery.
- **Measure plainness:** `python3 tools/elements/pace.py 0-34 <course files>` races the same computer
  drivers on the league courses and on yours. Below the tenth percentile of slow-downs or changes of
  direction a circuit is plain. On roads of `1.1` and more a smaller radius hardly helps, as drivers cut
  a single corner: add an S (two corners `2.5`–`4` units apart) or a hairpin.
- **Long jumps need a falling road to land on:** trace where the cars touch down and let the slope reach
  behind that place. `.17` after the lip of Scorpion Rift took a third of its bounces.
- **References for championship circuits are league courses `0`–`34` only.** Fun Mode arenas (`41`–`51`)
  have other goals.
- **Grid for twelve:** new roads get three rows of four places and `1.25` or more at the line, although
  the game starts eight cars today. See `seat()` in `tools/elements/course.cpp`.
- **Lap pacing:** Target **20–60 s** total race time (`55–120` units for 1 lap,
  or `45–70` units × 2–3 laps). Closed loops only (no two-ended tracks, no
  seams).

## 3. Elevation & Boost Ramps (League A Stage 5 Pattern)

Original Asphalt Duell courses use crisp engineered climbs (`0.17` to `0.33`
slope) with smooth transitions—never constant small crests that bounce the car
into endless engine revving.

- **Always smooth non-jump roads with `Path::graded()`:** Keep non-jump crests
  at or below **`0.10`** in `plan` (`drive` fails above 6 accidental hops/lap).
  Use `Path::joined()` wherever a branch meets the main road.
- **Designing a Boost Ramp (League A Stage 5 / D5 / F5 / G5 archetype):**
  In canonical League A Stage 5 (`DAT 4`), a V-cluster of 3 green boosters sits
  on a `0.33` upward ramp (`z = 0.30..0.37 → 0.50`) launching onto an elevated
  deck, followed by a second boost cluster along the overpass. To build a safe,
  satisfying boost ramp in `tools/track_studio`:
  1. **Straight approach:** Give `>= 2.5–3.5` units of straight alignment
     before the ramp so cars enter square (never place a boost ramp mid-turn).
  2. **Preserve the ramp:** List the ramp/lip region in `Grade::keep` (so
     `Path::graded()` does not flatten it) and in `track.airs` (so `drive`
     treats intentional flight separately from unwanted hops).
  3. **Place boosters intentionally:** Call `track.boosters(road, s, side, 3)`
     on the approach or ramp face (or on an elevated straight after landing).
  4. **Lower landing, long run-out:** Set the landing lip **strictly lower**
     than takeoff (`z_land < z_takeoff`) to prevent upward snap jerks, and give
     `>= 6` units of straight or wide-radius run-out after landing so boosted
     fast cars (`~5.5 u/s`) can hold the line.
  5. **Test both speed extremes:** Verify that the **slowest car** (`~2.1 u/s`,
     including after a respawn) clears or safely traverses the feature, and
     that the **fastest car** (`~3.5 u/s`, boosted to `~5.5 u/s`) does not
     overshoot the landing deck into a wall or abyss.
  6. **Respawn clearance:** Put `track.no_lines` starting at least `4–6` units
     before the ramp lip so a respawned slow car always gets full run-up.
  7. **CPU opponents:** They find the next piece of road by the distance left,
     and a jump has no road in the air. Race them over every jump before you
     dress the track (Stage F of
     [track-quality-audit](../track-quality-audit/SKILL.md)).
- **Overpasses & crossings:** Maximum **2 layers** at any screen point (never
  3 stacked roads in camera view). Provide `>= 0.50–0.80` vertical clearance,
  avoid landing a jump directly onto another lane, and keep lower tunnel/bridge
  exits open so the driver can track re-entry.
- **Flights below a bridge:** The game puts a car on the road within `0.1` of its
  height, so a car that flies just below a bridge ends on top of it and stays.
  `plan` names flights that pass nearer than `0.35` to another road. Put no
  booster between the last bend and such a jump: CPU cars still turn there, leave
  the road sideways in the air, and the bridge is the only road below them.
- **Climbs after a respawn:** A weak car that starts from zero beside a wall can
  hardly climb a slope of `0.32`. Use `0.25` where the straight is long enough.

## 4. Hazards, Surfaces, and Split Routes

Use interactive road elements (`track.boosters`, `track.thing`, `road.surface`)
to force real line choices rather than random frustration:

- **Boosters (`Thing::booster`):** Straight exits, climbs, or engineered boost
  ramps; never right before a hairpin or within the first few units of the
  start grid.
- **Hazards (`oil`, `glue`, `magma`, `brake`, `ice`):** Offset to one lane
  (e.g., guarding the fast inside apex or split shortcut) so attentive drivers
  can thread past them. Never wall off the entire road width with them. In the
  original `magma` (20 damage) belongs to theme 9 and `ice` (spin) to theme 1;
  a volcanic or snow circuit without its own trap misses its identity.
- **Verges:** The original widens the rough ground into crescents outside the
  bends (up to 23 % of the drivable area on volcanic courses), not into an even
  strip. Use `verge(road, course, side, from, to, wide)` in `tools/elements`.
- **Special surfaces:** `rough` (slows; burns in theme 9), `surface_ice` (1),
  `surface_mud` (2), `surface_grip` (3). Introduce them in clear, readable
  zones—not surprise single-face patches. The last three are extensions of the
  port. No league course has them, so leave them out of circuits that should
  feel like the original.
- **Branches (`track.branches`):** Offer an honest trade-off (e.g., ~10%
  shorter but narrow/rough vs. longer with clean boost exit). Verify both paths
  hit valid checkpoints and stay competitive.

- **Darkness (night circuits with dynamic lighting):** An unlit bend, underpass
  or shortcut is a layout decision, so choose it here. Headlights reach
  `4.9–6.3` units. Never put a jump, landing, fork or hazard at the end of a
  dark straight. See
  [NIGHT-LIGHTING.md](../track-terrain-dressing/references/NIGHT-LIGHTING.md).

## 5. Difficulty Calibration (`Entry::difficulty` 1–5)

| Tier | Road width | Tightest `r` | Elevation / Jumps | Hazards / Surfaces | Crossings / Splits |
| --- | --- | --- | --- | --- | --- |
| 1 Easy | `1.10–1.25` | `>= 1.0` | Gentle hills, `<= 1` safe jump | Occasional boost, wide shoulders | 0–1 simple bridge |
| 2 Medium | `1.00–1.15` | `0.80–1.0` | Clear climbs, 1 boost ramp or jump | 1–2 hazard spots or boost pads | 1 overpass or 1 split |
| 3 Demanding | `0.95–1.10` | `0.65–0.85` | Steep drops/climbs, boost ramp(s) | Off-apex oil/glue/magma, rough cuts | 1–3 overpasses or split |
| 4 Hard | `0.95–1.05` | `0.60–0.75` | Big elevation (`1.5+`), technical jumps | Magma/ice/brakes, special surfaces | Multi-crossing or tight fork |
| 5 Expert | `0.90–1.00` | `0.55–0.65` | Continuous grade & rim work | Narrow recovery margins, chained hazards | Complex weave, high precision |

## 6. Mandatory Pre-Dressing Verification

Always validate the layout **before** writing `dress(Work &w)`:

```sh
cmake --build --preset release --target mcr_track_studio
build/release/mcr_track_studio plan <track> /tmp/<track>_plan.ppm
build/release/mcr_track_studio drive <track> extracted/asphalt-duell/datfile.dat /tmp/layout_check
```

Do not proceed to dressing until:
- `plan` reports `crest <= 0.10` on every non-jump road, **0** 3-road stacks,
  and **0** folded tight bends (`left inside < 0.12`).
- `drive` finishes **8/8 cars** on every branch with **0 crashes**, **`<= 6`
  hops/lap** (aim for `< 2`), **0 landing snaps `> 0.06`**, and **2/2 wild
  recoveries** per car.
- The plan image shows clean, unmistakable circuit geometry that passes every
  anti-oval check in Section 1.

Next step: apply [track-terrain-dressing](../track-terrain-dressing/SKILL.md)
for terrain and scenery, then
[track-quality-audit](../track-quality-audit/SKILL.md) before shipping.
