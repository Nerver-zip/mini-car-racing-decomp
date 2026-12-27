---
title: "Off the Road: the 21 tracks of the Experimental League"
summary: "Get, open and play Off the Road, the 21 new tracks that the Experimental League adds to the Time Trial, with a catalogue of all of them: difficulty, times, what was checked and what is known to be imperfect."
category: guide
status: current
tags:
  - experimental-league
  - tracks
  - time-trial
  - catalogue
---

# Off the Road: the 21 tracks of the Experimental League

Twenty-one tracks that the original never had, each a place of its own and a closed loop. Players see
them as one list with the name *Off the Road*. In code, files and settings the feature keeps its
working name, Experimental League. The tracks belong to the Time Trial of the Enhanced experience and to
nothing else: not to the Championship, the World Tour, Versus, Fun modes or LAN.

The first version had 30 tracks. After the owner had driven all of them, nine left the league and the
others were reworked: [review and what came of it](../analysis/evidence/OFF-THE-ROAD-REVIEW.md).

- Why it is built this way: [ADR-0010](decisions/0010-EXPERIMENTAL-LEAGUE.md)
- How to make or change a track: [TRACK-STUDIO.md](TRACK-STUDIO.md)
- Files: [formats/EXPERIMENTAL-LEAGUE.md](../formats/EXPERIMENTAL-LEAGUE.md)
- What was measured, and how: [MCRE-06-REPORT.md](MCRE-06-REPORT.md)

## Play

You need your own copy of the game, as for everything here ([README](../README.md)).

1. In the [launcher](LAUNCHER.md) choose **Experience > Enhanced**.
2. Under **Off the Road** select **Download** (about 80 MB, 120 MB on the disk).
3. If you like, open **Graphics and artwork** and get the tracks
   [in high definition](GRAPHICS.md#off-the-road-in-high-definition) as well.
4. In the game: **Single Player**, choose a driver, **Time Trial**, choose a car. On the page with the
   courses press `>>` until after League G. Everything is open from the start.

| Control | Does |
| --- | --- |
| Click on a name | Chooses the track |
| `<` and `>`, or the arrow keys on the list | The previous and next track |
| `<<` and `>>` | The top of the previous and next column; before the first comes League G |
| Random | Any of the 21 |

The best times are kept in `ExperimentalLeague.json` beside the driver profiles. The original's
records, profiles and statistics do not change. Times on tracks that have left the league stay in the
file. The switch *Off the Road* in the launcher turns the whole thing off, and so does
[*Custom modes*](ENHANCED.md#the-original-game-with-a-better-picture).

## Build the tracks yourself

```bash
cmake --preset release
cmake --build --preset release                                 # the game
cmake --build --preset release --target experimental-league    # the 21 tracks
cmake --build --preset release --target experimental-league-hd # and in high definition
build/release/mini-car-racing --experience enhanced --data /path/to/asphalt-duell
```

The presets use Ninja. Without it, add `-G "Unix Makefiles"` to the first line and `-j8` to the
next three.

Every picture is computed from code. That takes about half an hour on eight cores, and about two
hours more in high definition. The tracks lie beside the game afterwards, and the game finds them there. Without them the league does not
appear, and a line in the log says why.

## Catalogue

<!-- catalogue: begin -->
| | Track | Theme | Difficulty | Race | Lap | Road |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | [Saltwind Causeway](#1-saltwind-causeway) | Harbour islands | Easy | 17 to 26 s | the same | 60 |
| 2 | [Harvest Run](#2-harvest-run) | Golden fields at harvest | Medium | 35 to 52 s | 18 to 26 s | 2 laps of 67 |
| 3 | [Sakura Garden](#3-sakura-garden) | Five gardens in blossom | Medium | 39 to 54 s | 20 to 27 s | 2 laps of 61 |
| 4 | [Thunder Dome](#4-thunder-dome) | Supercross under floodlights | Demanding | 42 to 54 s | 21 to 27 s | 2 laps of 63 |
| 5 | [Paperwork](#5-paperwork) | A desk after hours | Medium | 29 to 40 s | the same | 96 |
| 6 | [Midnight Snack](#6-midnight-snack) | A dish of pasta by candlelight | Demanding | 28 to 40 s | the same | 96 |
| 7 | [Checkmate](#7-checkmate) | A chess board come apart | Hard | 23 to 31 s | the same | 75 |
| 8 | [Nineteenth Hole](#8-nineteenth-hole) | Golf links by the sea | Medium | 29 to 44 s | 15 to 22 s | 2 laps of 57 |
| 9 | [Dockside Shuffle](#9-dockside-shuffle) | Container port | Medium | 49 to 71 s | 16 to 24 s | 3 laps of 58 |
| 10 | [Crucible](#10-crucible) | Steelworks | Hard | 21 to 29 s | the same | 73 |
| 11 | [Deepcut](#11-deepcut) | Open-cast copper mine | Demanding | 26 to 37 s | the same | 93 |
| 12 | [Motherboard](#12-motherboard) | Inside a computer | Demanding | 25 to 33 s | the same | 83 |
| 13 | [Spillway](#13-spillway) | A dam and its valley | Demanding | 26 to 37 s | the same | 89 |
| 14 | [Caldera Run](#14-caldera-run) | Living volcano | Hard | 21 to 29 s | the same | 71 |
| 15 | [Sporewood](#15-sporewood) | Glowing forest at night | Demanding | 22 to 31 s | the same | 82 |
| 16 | [Coral Deep](#16-coral-deep) | Sunken road on a reef | Demanding | 19 to 27 s | the same | 66 |
| 17 | [Final Approach](#17-final-approach) | Airport at sunset | Medium | 21 to 29 s | the same | 74 |
| 18 | [Orbital](#18-orbital) | A station above the clouds | Hard | 35 to 47 s | 17 to 23 s | 2 laps of 62 |
| 19 | [Skyhook Isles](#19-skyhook-isles) | Islands in the sky | Hard | 27 to 38 s | the same | 91 |
| 20 | [Penrose](#20-penrose) | An impossible palace | Medium | 21 to 27 s | the same | 73 |
| 21 | [Clockwork](#21-clockwork) | Inside a great clock | Expert | 40 to 54 s | 20 to 27 s | 2 laps of 67 |

*Race* and *Lap* go from the fastest to the slowest of the eight cars, driven by the test driver of
the Track Studio. No person has set a time yet. *Road* is in the game's units: a car is 0.42 long.

## The tracks

### 1. Saltwind Causeway

A holiday road around a bay: village quay, lighthouse cape, a causeway through the shallows and an arched bridge home.

- **Theme:** Harbour islands. **Difficulty:** Easy. **Id:** `saltwind`.
- **Driving:** flowing bends, sea on both sides, gentle hills.
- **Place:** Harbour village with the inn on its quay, trawlers and sails in the bay, striped beach huts, a lighthouse on a cape, a causeway where a whale leaps, an arched stone bridge.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 22.22 s.
- **Limits:** None known.

### 2. Harvest Run

Farm lanes wander past pumpkins, sunflowers and wheat and dive into the corn. A rough cut through the stalks saves a few lengths.

- **Theme:** Golden fields at harvest. **Difficulty:** Medium. **Id:** `harvest`.
- **Driving:** wide dirt lanes, rolling hills, a corn maze, a rough cut, a wooden bridge, boosters.
- **Place:** Red barn with silo, farm stall and orchard, corn maze with a scarecrow, windmill, brook with a plank bridge, fields of lavender, sunflowers, wheat and pumpkins.
- **Checked:** Headless: 16 of 16 drives finished (8 cars on 2 ways); 32 of 32 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 44.78 s.
- **Limits:** None known.

### 3. Sakura Garden

Seen from above the road is a cherry blossom. Every petal holds another garden: torii, raked sand, bamboo, a tea house and a pond with koi.

- **Theme:** Five gardens in blossom. **Difficulty:** Medium. **Id:** `sakura`.
- **Driving:** flowing bends left and right, one gentle climb, two laps.
- **Place:** Five gardens round a pond: a row of torii, raked sand, bamboo, a tea house, two arched red bridges and a pagoda under cherry trees.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.2 s at a time. In the game: car 5 in 41.12 s.
- **Limits:** None known.

### 4. Thunder Dome

Clay, noise and big air. A tabletop, whoops and rollers fold into one arena, and the last ramp throws you across the lane you have just left.

- **Theme:** Supercross under floodlights. **Difficulty:** Demanding. **Id:** `thunder`.
- **Driving:** wide berms, a row of whoops, a leap over your own lane, two laps.
- **Place:** Floodlit stadium with full stands, plain foam barriers, a plywood ramp between flames, two monster trucks, a wall of light.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.8 s at a time. In the game: car 5 in 48.15 s.
- **Limits:** None known.

### 5. Paperwork

Black tape between pencils and dominoes. A ruler climbs to the dictionary; from its cover you fly back to the desk.

- **Theme:** A desk after hours. **Difficulty:** Medium. **Id:** `paperwork`.
- **Driving:** ramp and jump, dominoes, tight bends round office things.
- **Place:** Pencil and domino barriers, a ruler ramp, a dictionary, keyboard, tape roll, cutting mats, letters and paper balls.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.4 s at a time. In the game: car 5 in 34.66 s.
- **Limits:** None known.

### 6. Midnight Snack

The road is one endless noodle. It winds over and under itself through sauce and meatballs, and somebody has already had a bite.

- **Theme:** A dish of pasta by candlelight. **Difficulty:** Demanding. **Id:** `midnight`.
- **Driving:** a woven road with five crossings, wide sweeping bends, one jump.
- **Place:** One endless noodle in sauce between meatballs, a fork, gingham cloth, bread and candlelight.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 34.65 s, car 8 in 27.87 s.
- **Limits:** None known.

### 7. Checkmate

Sixty-four blocks at different heights, and the road crosses them like a knight: two squares on, one to the side. One block has slipped out of line.

- **Theme:** A chess board come apart. **Difficulty:** Hard. **Id:** `checkmate`.
- **Driving:** twenty-seven right angles, climbs and drops from block to block, one gap.
- **Place:** Sixty-four wooden blocks, a game one move from its end, rows of pawns as barriers, a clock, books and coffee.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 26.01 s.
- **Limits:** None known.

### 8. Nineteenth Hole

A broad fairway that swings between bunkers, ponds and giant golf balls and over the burn on a stone bridge.

- **Theme:** Golf links by the sea. **Difficulty:** Medium. **Id:** `nineteenth`.
- **Driving:** wide road, long flowing bends, one bridge, nothing in the way.
- **Place:** Striped fairway with chalk lines, a stone bridge over a burn; bunkers, ponds and giant balls beside the way, gorse, clubhouse and lighthouse.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 37.42 s.
- **Limits:** None known.

### 9. Dockside Shuffle

Pick your own way through the streets of a container yard: all are equally long. Then up the ramp and over the deck of a ship.

- **Theme:** Container port. **Difficulty:** Medium. **Id:** `dockside`.
- **Driving:** a street grid with six ways through, square corners, a drive over a ship and a jump off its bow.
- **Place:** Streets between four blocks of containers, gantry cranes, forklifts and trucks, a freighter that the road boards by a ramp and leaves over its open bow.
- **Checked:** Headless: 32 of 32 drives finished (8 cars on 4 ways); 64 of 64 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 60.62 s.
- **Limits:** None known.

### 10. Crucible

Round the casting pit, over the molten runner, through the rolling mill and back on a strip of steel that still glows.

- **Theme:** Steelworks. **Difficulty:** Hard. **Id:** `crucible`.
- **Driving:** a high strip that crosses the low road twice, a jump over molten steel, a wet and slippery cooling line.
- **Place:** Casting pit, ladle that pours steel, rolling mill, a glowing strip as a high road, a cooling line under water.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.9 s at a time. In the game: car 5 in 25.19 s.
- **Limits:** Dark by design; the edge of the road is told by its lights and hazard stripes.

### 11. Deepcut

Flat out over the conveyor bridge, then down the haul road that winds back under it three times.

- **Theme:** Open-cast copper mine. **Difficulty:** Demanding. **Id:** `deepcut`.
- **Driving:** the longest straight of the league on a bridge, a road that weaves under itself three times, a deep pit.
- **Place:** Conveyor bridge over a stepped pit, haul road below it, giant excavators, coloured terraces, a green lake at the bottom.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.8 s at a time. In the game: car 5 in 32.97 s, car 8 in 26.39 s.
- **Limits:** None known.

### 12. Motherboard

Follow the gold trace: over a via, up the ribbon cable, along the graphics card and back under it.

- **Theme:** Inside a computer. **Difficulty:** Demanding. **Id:** `motherboard`.
- **Driving:** only 45-degree bends, two jumps, a high road that crosses above the low one.
- **Place:** Gold trace with solder points, chips and capacitors like a town, ribbon cable, graphics card with fans, a via.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 1.0 s at a time. In the game: car 5 in 29.41 s, car 8 in 24.88 s.
- **Limits:** None known.

### 13. Spillway

Over the crest of the dam, down the spillway with the water, across the river below the outlets, and all the way up again.

- **Theme:** A dam and its valley. **Difficulty:** Demanding. **Id:** `spillway`.
- **Driving:** a long fast drop, a river bridge, climbing hairpins.
- **Place:** Curved dam with reservoir and sailing boats, spillway chute, three outlets, power house, flowering pine valley with tents, and canoes on the river.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.8 s at a time. In the game: car 5 in 32.15 s.
- **Limits:** None known.

### 14. Caldera Run

Climb a volcano, race round the rim of its boiling crater, jump the breach and dive down beside the river of lava.

- **Theme:** Living volcano. **Difficulty:** Hard. **Id:** `caldera`.
- **Driving:** long climb, crater rim, jump over lava, hairpins.
- **Place:** Boiling crater, breach with a fall of lava, glowing river down to a smoking sea, palm beach with huts.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 25.18 s.
- **Limits:** None known.

### 15. Sporewood

A road tied in a knot under giant mushrooms: three times over a fallen trunk, three times under it.

- **Theme:** Glowing forest at night. **Difficulty:** Demanding. **Id:** `sporewood`.
- **Driving:** trefoil knot with three crossings, constant climbs and dips, long flowing bends.
- **Place:** Giant glowing mushrooms, fallen trunks as bridges, spores in the air, roots and a dark glade.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.9 s at a time. In the game: car 5 in 28.61 s, car 8 in 22.28 s.
- **Limits:** None known.

### 16. Coral Deep

Follow a sunken road round the blue hole of the octopus, over a rock arch, along the deck of a wreck and off its broken end.

- **Theme:** Sunken road on a reef. **Difficulty:** Demanding. **Id:** `coral`.
- **Driving:** full circle that crosses itself, wreck deck, jump, flowing bends.
- **Place:** Blue hole with an octopus, rock arch, wreck with a deck to drive on, coral, fish and shafts of light.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 23.48 s.
- **Limits:** None known.

### 17. Final Approach

Two broad runways that cross on the ground, a dance between the gates, and a long sweep past a parked jumbo.

- **Theme:** Airport at sunset. **Difficulty:** Medium. **Id:** `approach`.
- **Driving:** very wide and fast straights, a level crossing with yourself, one continuous surface.
- **Place:** Two crossing runways, gates with airliners, control tower, a flat taxiway, a parked jumbo.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 25.14 s.
- **Limits:** None known.

### 18. Orbital

Weight is a rumour up here. Round the ring, out past the solar wings, and two long leaps by way of the docked ship.

- **Theme:** A station above the clouds. **Difficulty:** Hard. **Id:** `orbital`.
- **Driving:** low gravity, two floating leaps, a long ring.
- **Place:** Ring station over a planet, solar wings, truss, docked shuttle that is part of the road, asteroids.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 41.17 s.
- **Limits:** Theme 5 is the original's Moon: cars float over the jumps.

### 19. Skyhook Isles

Six islands hang on chains above the clouds. Two leaps, four rope bridges, and a hole in the ring that the brave cut straight across.

- **Theme:** Islands in the sky. **Difficulty:** Hard. **Id:** `skyhook`.
- **Driving:** two long jumps, rope bridges, a climb, a short cut over a hole.
- **Place:** Six islands on chains, rope bridges, waterfalls into the clouds, windmill, balloons.
- **Checked:** Headless: 16 of 16 drives finished (8 cars on 2 ways); 32 of 32 reckless drives came back. Always in sight. In the game: car 5 in 33.02 s.
- **Limits:** None known.

### 20. Penrose

The roof walk of a palace out of an etching. It runs through its own gate, climbs round the towers and comes back over the top.

- **Theme:** An impossible palace. **Difficulty:** Medium. **Id:** `penrose`.
- **Driving:** square corners, two long straights, one gate to pass under and over.
- **Place:** A palace whose roof walk runs through its own gate and later over it, towers with teal domes, arcades, an impossible golden triangle in the court.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.8 s at a time. In the game: car 5 in 24.04 s, car 8 in 20.54 s.
- **Limits:** None known.

### 21. Clockwork

Two laps on the rims of eight wheels: round the dial, down to the great wheel, over the balance and up along the spring.

- **Theme:** Inside a great clock. **Difficulty:** Expert. **Id:** `clockwork`.
- **Driving:** narrow rims, constant change of direction, long slopes from wheel to wheel.
- **Place:** Eight geared wheels, a dial with roman figures, balance, springs, screws and jewels.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 46.94 s.
- **Limits:** None known.
<!-- catalogue: end -->
