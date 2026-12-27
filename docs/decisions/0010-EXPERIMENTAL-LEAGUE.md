---
title: "ADR-0010: New tracks as an experimental league of the Time Trial"
summary: "How new courses enter the game without touching the original's: a computed asset package, course numbers and records of their own, two small physics extensions, and what the league must not reach."
category: decision
status: current
tags:
  - experimental-league
  - tracks
  - assets
  - architecture
---

# ADR-0010: New tracks as an experimental league of the Time Trial

The Experimental League adds 21 courses to the Time Trial of the Enhanced
experience, under the name *Off the Road*. It has no place in the Championship, the World Tour,
Versus, Fun modes or LAN.

Guide for players and the catalogue: [EXPERIMENTAL-LEAGUE.md](../EXPERIMENTAL-LEAGUE.md).
Guide for track authors: [TRACK-STUDIO.md](../TRACK-STUDIO.md).
Files: [EXPERIMENTAL-LEAGUE.md](../../formats/EXPERIMENTAL-LEAGUE.md).

## Context

An original course is one resource: a picture of the whole map seen from one
direction, drivable triangles, walls, lines of the route, and maps of places
where the picture hides or shades a car. The picture was rendered once, from a 3D
scene that nobody has. So a new course needs a scene, a renderer with the same
projection, and geometry that agrees with the picture to the pixel.

## Decision

1. **The original's own course format.** The game reads a new course with the
   decoders, the physics and the renderer that it uses for the original's.
   Whatever holds for those holds here: 120 ticks a second, the
   countdown, walls, records, the ghost, widescreen and high resolution.
2. **Courses are computed, never drawn or collected.** `tools/track_studio`
   holds each track as code: a layout and a scene. A path tracer renders
   it, and the same roads give the geometry. No picture, model, font or sound from
   anywhere else, and no image model. Provenance is the source file.
3. **An asset package, computed and not committed.** The package is about 120 MB, all of it
   from code. The build target `experimental-league` makes it and puts it beside the
   game. The repository keeps the sources and the hash of every published file
   (`packaging/computed/`). The owner approved publishing the finished files in December 2026,
   because nothing in them comes from the original.
4. **Numbers and records of their own.** The courses count from 1000; the
   original's resources end at 849. Records lie in `ExperimentalLeague.json` under the
   track's permanent id. The original's profile has places for its own 35 courses and
   is never written for these. The races stay out of the driver statistics.
5. **One more page behind League G.** `>>` leads on from League G. The page
   keeps the selector's arrows, preview and buttons, and lists all names at
   once, because 21 presses of an arrow are no navigation. All tracks are open from the start.
6. **Only where it belongs.** One function, `frontend_experimental_league`,
   says whether the page is open: only in the Time Trial of one player, only with the
   feature on and the package present. Classic never looks for it.
7. **Players ask for it.** The tracks are ten times as large as the game and serve one mode.
   So the game names the package as an [optional one](0007-ASSET-PACKAGES.md#later-optional-and-computed-packages):
   the launcher offers it beside the switch *Off the Road* and never adds it to an update by itself.
8. **One list, not series of five.** The first version had 30 tracks in six series. The review by
   the owner removed nine, and the division never meant anything to a player. The tracks are now one
   list, *Off the Road*, the start of a pack for single players. The package may still have several series of
   any size; `experimental_blocks` lays out whatever comes. Track ids stay, so records do too.
9. **Closed loops only.** Races from one point to another and a road that closed by moving the car looked
   unfinished or broken to the owner. The studio refuses neither, but no track uses them.
10. **High definition is drawn, not enlarged.** The original's courses exist only as small pictures,
   so a network enlarges them on the player's computer. These courses exist as scenes. The studio
   renders each one again with four pixels for one, and the results are a second package,
   `experimental-league-hd`. The switch *Enhanced textures* shows them, as it does for all other
   artwork, and a track without them looks as before. The pictures change nothing else: faces, walls,
   hidden places and times come from the course file, whose SHA-256 each picture file names.
11. **JPEG in the package, BC7 on the graphics card.** As finished textures the 21 tracks would be 2.6 GB.
   JPEG at quality 90 makes 333 MB of them. The threads that already read ahead of the car
   unpack each page, which takes about a tenth of a second.

## Extensions of the engine

Some tracks needed more than the original offers. Both additions are data of a course, and the
original's courses cannot contain them. Of the present tracks only Crucible uses a surface (ice) and none a seam. The
seam stays in the simulation, because recorded races of the first version need it to be replayed.

- **Surfaces** (`ExtraSurface`): bits 2 to 5 of a face's flags name ice, mud or
  grip, with factors for throttle, side grip and drag. Observed: the 52 original course
  resources use only the values 0, 1 and 2 in that byte.
- **Seam** (`RouteSeam`): a car that crosses a line is moved along the view.
  On the picture nothing changes, but a road that climbs all the way round can
  close. It comes with the package, not with the course file.

The original courses drive as before: `mcr_physics_digest` gives the same output, bit
for bit, with and without the extensions ([report](../MCRE-06-REPORT.md#original-content)).

## Left out

- An editor or a format for mods. The studio is a tool for this repository.
- Opponents: the league has no lines for them and no races against them.
- New music, sounds or cars.
