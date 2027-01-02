---
title: "Track studio"
summary: "How the courses of the Experimental League are made: view, physics limits, layout and dressing tools, and what a track must be. Read before adding or changing one of those tracks."
category: guide
status: current
tags:
  - tracks
  - tooling
  - experimental-league
---

# Track studio

`tools/track_studio` makes the courses of the Experimental League. A track is
one C++ file that lays out roads and builds a scene around them. The studio
renders that scene from the game's fixed viewpoint with a path tracer of its
own and writes everything the game needs in the original's course format:
picture, drivable faces, walls, checkpoints, hidden places, shade, minimap,
start lamps and records. No picture, model or sound comes from elsewhere.

## A track file

`tools/track_studio/tracks/NN_name.cpp` holds two functions and one entry:

- `layout(Work &w)` fills `w.track`: roads, areas, start, checkpoints, rules.
- `dress(Work &w)` fills `w.scene`: ground, road surface, everything one sees.
- `const Register add{{number, id, name, theme, text, difficulty, features, layout, dress}};`

`06_paperwork.cpp` (objects on a flat table, a jump), `01_saltwind.cpp`
(landscape with water) and `13_deepcut.cpp` (a road that passes over itself)
are good examples. The text appears in the menu, five lines of about 40
letters at most. The id is permanent: records are kept under it. The number
only orders the files and may leave gaps: the game counts the tracks itself.
All tracks form one list, *Off the Road*.

## The view

The camera never turns. Lay tracks out in picture directions:
`at_uv(u, v, z, width)` and `uv(u, v)` take `u` to the right of the picture and
`v` away from the viewer. `to_uv` goes back. `uv_yaw` turns "right in the
picture" into a yaw; `uv_yaw + pi / 2` looks away from the viewer.

- One unit of `u` is 282 pixels wide, one unit of `v` only 96 pixels high and
  one unit of height 265 pixels. A race shows 640 by 460 pixels, so 2.3 units
  across and 4.8 deep. Things a player should notice stand within 2 units of
  the road.
- A race shows only about 230 pixels above and below the car: 2.4 units of `v`,
  or less than one of height. What stands behind the last road must have its foot
  within 1.5 units of it, or no player ever sees it.
- A thing of height `h` hides the ground up to `2.75 * h` behind it (greater
  `v`). `Land::room(p)` says how high something may stand at `p` before it
  hides a road. Ask it for everything in front of a road, in dress code and
  not by eye. Behind the last road there is no limit.
- Light comes from the front right, so shadows fall to the left, as in the
  original. `sun(scene, 38, 42, ...)` is the usual direction. Keep it: the game
  draws the shadow of the car itself that way.
- A car is .42 long and .2 wide. A road is .95 to 1.35 wide, up to 2.4 for a
  very fast track. Half the map (`track.extent`) is 13 to 15 for usual tracks
  and 30 at most.
- `u` may span about 30 units, `v` about 45. Height counts as `v`: one unit up
  is 2.75 units of `v` on the picture.

## Physics worth knowing

- Cars reach 2.2 to 3.5 units per second. A bend of radius 1 slows them, one of
  radius .6 is a hairpin, one above 2 is flat out for most.
- A green booster pushes for one second and takes a car to about 5.5. After it
  a car needs 6 or more units of straight road or a wide bend.
- Gravity is 3. A car that leaves a ledge of height `h` at speed `s` flies
  `s * sqrt(2 * h / 3)`; with a ramp up it flies further. Plan gaps for the
  slowest car (2.1) and landings for the fastest (3.5). Put the last place to
  return before a jump at least 4 units before the ramp (`track.no_lines`), or
  a slow car can never make it.
- Usual climbs are up to .16 per unit, short ramps up to .3.
- A car rests on one point. Where the road falls away faster than it can follow, it leaves the
  ground, the engine howls and the wheels do not steer. Many small crests feel like driving on air. So
  every road goes through `Path::graded()`, which evens out slopes and leans a climbing bend like a
  plane. `plan` prints the sharpest crest of each road: .1 is the limit. `drive` counts the hops and
  fails a track with more than six in a lap. Ramps meant for jumping go in `Grade::keep` and `track.airs`.
- The game puts a car on the road that lies within .1 of its height. A car that flies close below a
  bridge lands on top of it and stays there. `plan` names every place where a fast car flies nearer
  than .35 to another road: start the jump earlier, or move the bridge.
- A car sinks as soon as it is over a gap, and a landing edge above it lifts it
  at once. Lay every landing lower than the take-off. `drive` names the others
  ("landing too high"); above .1 a player sees the jerk.
- A jump over another lane must land beyond the edge of that lane. Between the
  two edges the car belongs to the lower lane and is lifted from there.
- A bend needs four or five knots on a real arc and should be nearly level. When
  the inner edge of a tight bend folds over, its faces throw cars into the air.
  `plan` names such bends.
- No booster in a bend, before a jump, or within a few units of the start: the
  slowest car cannot hold what follows. A run-up for the slowest car from rest
  is about 6 units.
- Where nothing drivable lies below, a car falls until `track.fall` and is
  destroyed. It returns on the last line it crossed, after one second.
- Lines are placed by the studio along the main road, except where another
  road crosses above or below. Checkpoints must be on such free road.
- `rough` ground slows cars. With theme 9 rough ground also burns them.
  Theme 5 is the Moon: slow, floating, long jumps.
- `surface`: 1 ice (very slippery), 2 mud (slow, slides), 3 grip. These are
  extensions of this port, see [ADR-0010](decisions/0010-EXPERIMENTAL-LEAGUE.md).
- Things on the road: `track.boosters(road, s, side, count)` for green arrows
  and `track.thing(road, Thing::oil, s, side)`; glue stops a car, oil and ice
  spin it, magma damages it (20 of 80 to 140 health), `Thing::brake` pushes back.
  The original has magma on volcanic courses only and ice on snow courses only.
- One query of the game returns at most 400 faces. More around a car, and it falls through the
  road. `build` refuses such a course.

## Layout tools

- `Path::smooth(knots, closed)` goes through all knots, `Path::corners` has
  straight lines and round corners of radius `r`, `Path::points` takes a dense
  list, for circles and other exact shapes (closed: do not repeat the first).
- `Road` values along the way, each with `set(from, to, value, ease)`: `gap`
  (no road, for jumps), `level` (1 on a bridge: the land stays below it),
  `open_left`/`open_right` (no wall), `extra_left`/`extra_right` (rough ground
  beside the road), `rough`, `surface`, `bank`. `road.path.where(uv(u, v))` finds the place
  nearest to a point; near a crossing pick a point well away from the other road.
- `Area` is a surface of any outline with holes, for plazas, boards, halls and
  roofs. It joins roads that touch it at the same height (put the road's end a
  little inside the area). A main road must still lead through it: checkpoints
  and lines belong to `track.main`. A line there reaches only as wide as that
  road, so make a gate as wide as the way through, or use a wide main road.
- `Area::holes` cuts blocks out of a surface, as many as needed; `11_dockside.cpp` has a yard with
  four. `Area::reach` joins areas whose edges only come near each other. `Road::no_deck` is for a course
  over such ground: the areas carry the cars, the road only says where the race goes.
- Where two roads cross on one level, lay an `Area` over the crossing.
- `track.branches.push_back({road, leaves, returns})` adds another way: a road
  that starts and ends inside the main road. Checkpoints between are doubled. A
  fourth value lists places on it without lines, for jumps. `drive` tests every
  branch too. Opponents find the next line by the distance left, which shrinks on a way that is
  longer than the main road beside it. Above 1.2 times its length the studio therefore sets the lines
  there closer together.
- A track is a closed loop. `laps` is for short circuits. A race should last 20 to 60 seconds.
- `build` finds out which road passes in front of which on the picture and gives every face its layer.
  A car below is then hidden and the game shows its arrow instead. Two layers are all there is: `plan`
  names places where three roads lie behind each other.
- The game puts a lost car on the last line that it crossed, as far to the side as it was, between a
  tenth and nine tenths of the line. `build` tries every line and refuses the track if a car could not
  drive on from there.
- The studio and the game can also do tracks with two ends (`track.finish`) and seams that move a car
  along the view (`track.joined`). Players took both for faults, so no track uses them any more.

## Road markings and signs

Every road needs them, or a player cannot read the next bend. `06_paperwork.cpp` and `15_spillway.cpp`
set the standard. `mark(work, road, post, {...})` does all of it for one road:

- thin dashes in the middle that become one line through a bend, on request lines along the edges, worn as
  much as `wear` says. Six tracks have a middle line of their own in the material of the road and turn this
  one off with `centre = false`;
- on the straight before each sharp bend an arrow in each lane, as on the roads of the original;
- boards with chevrons outside the bend, only where they hide no road.

Its colours belong to the track. `skip` leaves out places such as gaps, `sharp` says which bends count.

## Dressing tools

`kit.hpp` has surfaces, land, roads, fences, plants, rocks, start, light and
lettering; `props.hpp` has vehicles, buildings, people and cargo; `mesh.hpp`
the basic shapes. Walls that stop cars are in `track.walls`, with the road on
their left: give every one of them something to see (`beside(wall, .06F)`),
and nothing where a car can leave the road. Use `line_up` to build barriers
out of objects and `split` where a barrier changes, for example from stone on
land to rope on a bridge.

A `Paint` is a function of the place (`h.p`), the texture place (`h.t`) and the
normal: write new ones for the track rather than reuse a plain colour. Texture
places of boxes are in local units. Large areas need several scales of
variation, wear, and marks that tell a story.

On night courses give poles, wires and open guard rails a material with `thin = true`, so that
headlights pass them ([why](DYNAMIC-LIGHTING.md#shadow-and-occlusion-integration)).

`scene.lights` may hold hundreds of lights; only those within `reach` count.
`glowing` paint shines but lights nothing by itself: add a `Light`, or use
`neon` and `lamp_post`. `scene.air` adds mist, `scene.backdrop` fills what is
behind everything, `bloom` makes bright things glow.

## What a track must be

1. **A shape of its own.** Its minimap must not look like another track's.
2. **A place, not a texture.** One idea that explains everything on the map,
   two or three landmarks that a player remembers, small things near the road
   that reward a second look, and something in every screenful of the race.
3. **Readable at speed.** The road contrasts with the ground, bends announce
   themselves, walls look like walls. The time and the minimap are white: no
   large white or very bright areas at the top of the screen, so keep pale
   things at or below about 80 % grey.
4. **Fair.** All eight cars finish. Slow cars make every jump, fast cars can
   hold every landing. A car that drives badly always comes back.
5. **Whole.** Every place that a race can show is dressed: about 2.5 units
   beyond the road at the sides and in front, 3.5 behind. Nothing floats,
   nothing pokes through the road.
   Nothing lies on the road that a car could take for an obstacle, and nothing solid looks as if one
   could drive through it. Writing is small and belongs to a thing in the scene: no big words.
6. **Original.** No brands, no characters or places from other games or films.

## Build

```bash
cmake --preset release && cmake --build --preset release --target experimental-league
```

renders every track whose files have changed and puts the asset package beside the
game of that build. All 21 take about half an hour on eight cores; a change in a
shared file of the studio renders all of them again. `MCR_TRACK_SAMPLES` sets the quality
(12). The target `experimental-league-hd` then draws every scene again at twice the size, with
`MCR_TRACK_HD_SAMPLES` (16) rays for a pixel, in strips so that memory stays small, and packs the
[pictures in high definition](../formats/EXPERIMENTAL-LEAGUE.md#in-high-definition). They belong to one exact
course file, so a changed track needs new ones. The target `experimental-league-check` drives all tracks with all cars and
needs the owner's copy of the game. For one track:

```bash
cmake --build --preset release --target mcr_track_studio
build/release/mcr_track_studio preview penrose /tmp/look.ppm .25 5
```

Without arguments the tool lists its commands.

## Check list

- `plan`: walls, gaps and lines are where they belong.
- `drive`: every car finishes with no or few crashes. Then with wild driving:
  no car stays stuck. The driver backs off, turns round and at last tries
  anything, so "STUCK" means a place that holds a car. After a wild drive it follows the way below the
  car, also when that is another branch. "health" is the least that the car had left on its clean run.
  "hidden" names stretches where the picture covers two thirds of the car or more. Short
  ones under a bridge or in a tunnel are fine; more than a second fails the check. The
  usual cause is a barrier between road and viewer: `near_side` tells which one that is,
  and .08 is high enough there.
- `preview` at a small scale for the composition, then `crop` at full size at
  the start, at every landmark and at every jump, crossing or fork.
- `obstacles TRACK`: scenery that stands on a road or covers it, a second or two per track. `build` stops at
  the first. Barriers do not count, and neither does paint: use `road_paint` or `on_road` for it, since
  other materials cast a shadow and look like a plate on the road.
  It also names stretches where scenery hides a car from the viewer for longer than 2 units (a second
  for the slowest car), such as the ground below a bridge that ends too early. Those do not stop `build`.
  Otherwise it looks no higher than a car. Whatever flies is painted on the road behind it, so ask `Land::room` first.
- `overpasses COURSE...`: whether cars are hidden below every bridge and seen on it. `build` and
  `check` ask the same.
- `build` reads the result back with the game's own decoders. "Unclear
  pixels" are places where a car would have to be hidden and seen at once.
