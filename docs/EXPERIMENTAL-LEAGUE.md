---
title: "Experimental League: 30 new tracks"
summary: "Build, open and play the 30 original tracks of the Time Trial's Experimental League, with a catalogue of all of them: pictures, difficulty, times, what was checked and what is known to be imperfect."
category: guide
status: current
tags:
  - experimental-league
  - tracks
  - time-trial
  - catalogue
---

# Experimental League: 30 new tracks

Thirty tracks that the original never had, each a place of its own. They belong to the
Time Trial of the Enhanced experience and to nothing else: not to the Championship, the World Tour,
Versus, Fun modes or LAN. This is an experiment on a branch, not a release.

- Why it is built this way: [ADR-0010](decisions/0010-EXPERIMENTAL-LEAGUE.md)
- How to make or change a track: [TRACK-STUDIO.md](TRACK-STUDIO.md)
- Files: [formats/EXPERIMENTAL-LEAGUE.md](../formats/EXPERIMENTAL-LEAGUE.md)
- What was measured, and how: [MCRE-06-REPORT.md](MCRE-06-REPORT.md)

## Build and start

You need your own copy of the game, as for everything here ([README](../README.md)).

```bash
cmake --preset release
cmake --build --preset release                              # the game
cmake --build --preset release --target experimental-league # the 30 tracks
build/release/mini-car-racing --experience enhanced --data /path/to/asphalt-duell
```

The presets use Ninja. Without it, add `-G "Unix Makefiles"` to the first line and `-j8` to the
other two.

The second build computes every picture from code, which takes about half an hour on eight cores. It puts the tracks beside the game, and the game
finds them there. Without them the league does not appear, and a line in the log says why.

In the game: **Single Player**, choose a driver, **Time Trial**, choose a car. On the page with the
courses press `>>` until after League G. Everything is open from the start.

| Control | Does |
| --- | --- |
| Click on a name | Chooses the track |
| `<` and `>`, or the arrow keys on the list | The previous and next track |
| `<<` and `>>` | The previous and next series; before the first comes League G |
| Random | Any of the 30 |

The best times are kept in `ExperimentalLeague.json` beside the driver profiles. The original's
records, profiles and statistics do not change. The switch *Experimental League* in the launcher
turns the whole thing off.

## Catalogue

<!-- catalogue: begin -->
| | Track | Theme | Difficulty | Race | Lap | Road |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | [Saltwind Causeway](#1-saltwind-causeway) | Harbour islands | Easy | 18 to 26 s | the same | 60 |
| 2 | [Harvest Run](#2-harvest-run) | Golden fields at harvest | Medium | 37 to 53 s | 18 to 26 s | 2 laps of 67 |
| 3 | [Sakura Garden](#3-sakura-garden) | Five gardens in blossom | Medium | 51 to 64 s | 26 to 32 s | 2 laps of 61 |
| 4 | [Avalanche Alley](#4-avalanche-alley) | Mountain in deep snow | Demanding | 20 to 28 s | the same | 70 |
| 5 | [Thunder Dome](#5-thunder-dome) | Supercross under floodlights | Demanding | 45 to 57 s | 23 to 28 s | 2 laps of 63 |
| 6 | [Paperwork](#6-paperwork) | A desk after hours | Medium | 29 to 40 s | the same | 96 |
| 7 | [Midnight Snack](#7-midnight-snack) | A dish of pasta by candlelight | Demanding | 29 to 41 s | the same | 96 |
| 8 | [Checkmate](#8-checkmate) | A chess board come apart | Hard | 28 to 36 s | the same | 75 |
| 9 | [33 RPM](#9-33-rpm) | A record on a turntable | Demanding | 32 to 48 s | the same | 116 |
| 10 | [Nineteenth Hole](#10-nineteenth-hole) | Golf links by the sea | Medium | 28 to 39 s | 14 to 19 s | 2 laps of 52 |
| 11 | [Dockside Shuffle](#11-dockside-shuffle) | Container port | Medium | 46 to 74 s | 15 to 25 s | 3 laps of 54 |
| 12 | [Crucible](#12-crucible) | Steelworks | Hard | 22 to 29 s | the same | 73 |
| 13 | [Deepcut](#13-deepcut) | Open-cast copper mine | Demanding | 27 to 37 s | the same | 93 |
| 14 | [Motherboard](#14-motherboard) | Inside a computer | Demanding | 25 to 34 s | the same | 83 |
| 15 | [Spillway](#15-spillway) | A dam and its valley | Demanding | 28 to 39 s | the same | 89 |
| 16 | [Caldera Run](#16-caldera-run) | Living volcano | Hard | 22 to 30 s | the same | 71 |
| 17 | [Fossil Run](#17-fossil-run) | Dinosaur dig on the steppe | Demanding | 18 to 25 s | the same | 62 |
| 18 | [Sporewood](#18-sporewood) | Glowing forest at night | Demanding | 22 to 31 s | the same | 82 |
| 19 | [Bayou Boards](#19-bayou-boards) | Boardwalks over a swamp | Demanding | 41 to 64 s | 21 to 32 s | 2 laps of 69 |
| 20 | [Coral Deep](#20-coral-deep) | Sunken road on a reef | Demanding | 19 to 27 s | the same | 66 |
| 21 | [Neon Cloverleaf](#21-neon-cloverleaf) | Motorway at midnight | Demanding | 25 to 33 s | the same | 88 |
| 22 | [Rooftop Relay](#22-rooftop-relay) | Old town on washing day | Hard | 28 to 35 s | 14 to 18 s | 2 laps of 38 |
| 23 | [Hedgerow Royale](#23-hedgerow-royale) | Palace garden in the morning | Demanding | 37 to 49 s | the same | 114 |
| 24 | [Final Approach](#24-final-approach) | Airport at sunset | Medium | 22 to 30 s | the same | 74 |
| 25 | [Double Dipper](#25-double-dipper) | Amusement park | Demanding | 37 to 52 s | the same | 111 |
| 26 | [Orbital](#26-orbital) | A station above the clouds | Hard | 38 to 52 s | 19 to 26 s | 2 laps of 62 |
| 27 | [Skyhook Isles](#27-skyhook-isles) | Islands in the sky | Hard | 28 to 39 s | the same | 91 |
| 28 | [Penrose](#28-penrose) | An impossible palace | Demanding | 32 to 41 s | 16 to 20 s | 2 laps of 47 |
| 29 | [Drawing Board](#29-drawing-board) | Inside an architect's plan | Demanding | 32 to 43 s | the same | 95 |
| 30 | [Clockwork](#30-clockwork) | Inside a great clock | Expert | 44 to 56 s | 22 to 28 s | 2 laps of 67 |

*Race* and *Lap* go from the fastest to the slowest of the eight cars, driven by the test driver of
the Track Studio. No person has set a time yet. *Road* is in the game's units: a car is 0.42 long.

## Grand Tour

### 1. Saltwind Causeway

![Saltwind Causeway: the whole map and a moment of a race](https://github.com/user-attachments/assets/3c8f87f2-90d0-4762-a3eb-e95448bffa98)

A holiday road around a bay: village quay, lighthouse cape, a causeway through the shallows and an arched bridge home.

- **Theme:** Harbour islands. **Difficulty:** Easy. **Id:** `saltwind`.
- **Driving:** flowing bends, sea on both sides, gentle hills.
- **Place:** Harbour village with the inn on its quay, trawlers and sails in the bay, striped beach huts, a lighthouse on a cape, a causeway where a whale leaps, an arched stone bridge.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 22.45 s.
- **Limits:** None known.

### 2. Harvest Run

![Harvest Run: the whole map and a moment of a race](https://github.com/user-attachments/assets/2317be8c-618a-4f2d-bc57-78356b069c6c)

Farm lanes wander past pumpkins, sunflowers and wheat and dive into the corn. A rough cut through the stalks saves a few lengths.

- **Theme:** Golden fields at harvest. **Difficulty:** Medium. **Id:** `harvest`.
- **Driving:** wide dirt lanes, rolling hills, a corn maze, a rough cut, a wooden bridge, boosters.
- **Place:** Red barn with silo, farm stall and orchard, corn maze with a scarecrow, windmill, brook with a plank bridge, fields of lavender, sunflowers, wheat and pumpkins.
- **Checked:** Headless: 16 of 16 drives finished (8 cars on 2 ways); 32 of 32 reckless drives came back. Always in sight. In the game: car 5 in 46.26 s.
- **Limits:** None known.

### 3. Sakura Garden

![Sakura Garden: the whole map and a moment of a race](https://github.com/user-attachments/assets/6481c8d2-96f2-4d26-b2e2-95940e20f47e)

Seen from above the road is a cherry blossom. Every petal holds another garden: torii, raked sand, bamboo, a tea house and a pond with koi.

- **Theme:** Five gardens in blossom. **Difficulty:** Medium. **Id:** `sakura`.
- **Driving:** flowing bends left and right, one gentle climb, two laps.
- **Place:** Five gardens round a pond: a row of torii, raked sand, bamboo, a tea house, two arched red bridges and a pagoda under cherry trees.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 52.23 s.
- **Limits:** None known.

### 4. Avalanche Alley

![Avalanche Alley: the whole map and a moment of a race](https://github.com/user-attachments/assets/9eabf603-2e2e-4b66-957d-94731ec6be94)

From the summit down a viaduct that winds below itself, over the gap an avalanche has torn, and across the frozen lake.

- **Theme:** Mountain in deep snow. **Difficulty:** Demanding. **Id:** `avalanche`.
- **Driving:** a downhill sprint, a spiral viaduct that passes under itself, a jump, slippery ice.
- **Place:** Summit station, brick viaduct that winds below itself, the torn slope of the avalanche, a frozen lake with skaters, a snowed-in village.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 24.51 s.
- **Limits:** None known.

### 5. Thunder Dome

![Thunder Dome: the whole map and a moment of a race](https://github.com/user-attachments/assets/34a8435e-8525-44ef-940e-41ef26c59cb8)

Clay, noise and big air. A tabletop, whoops and rollers fold into one arena, and the last ramp throws you across the lane you have just left.

- **Theme:** Supercross under floodlights. **Difficulty:** Demanding. **Id:** `thunder`.
- **Driving:** wide berms, a row of whoops, a leap over your own lane, two laps.
- **Place:** Floodlit stadium with full stands, foam barriers of invented sponsors, plywood ramp between flames, two monster trucks, a wall of light.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.5 s at a time. In the game: car 5 in 49.98 s, car 1 in 55.15 s, car 8 in 45.27 s.
- **Limits:** A slow car that leaves the last ramp askew can be lifted by up to 0.12 when it lands.

## Small World

### 6. Paperwork

![Paperwork: the whole map and a moment of a race](https://github.com/user-attachments/assets/6f6bf631-fe5b-4be0-8d82-3cdc10630734)

Black tape between pencils and dominoes. A ruler climbs to the dictionary; from its cover you fly back to the desk.

- **Theme:** A desk after hours. **Difficulty:** Medium. **Id:** `paperwork`.
- **Driving:** ramp and jump, dominoes, tight bends round office things.
- **Place:** Pencil and domino barriers, a ruler ramp, a dictionary, keyboard, tape roll, cutting mats, letters and paper balls.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.5 s at a time. In the game: car 5 in 34.81 s.
- **Limits:** None known.

### 7. Midnight Snack

![Midnight Snack: the whole map and a moment of a race](https://github.com/user-attachments/assets/b0c40c8b-73ad-4226-b824-61d1af692794)

The road is one endless noodle. It winds over and under itself through sauce and meatballs, and somebody has already had a bite.

- **Theme:** A dish of pasta by candlelight. **Difficulty:** Demanding. **Id:** `midnight`.
- **Driving:** a woven road with five crossings, wide sweeping bends, one jump.
- **Place:** One endless noodle in sauce between meatballs, a fork, gingham cloth, bread and candlelight.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 35.83 s.
- **Limits:** None known.

### 8. Checkmate

![Checkmate: the whole map and a moment of a race](https://github.com/user-attachments/assets/b2e35f43-ef86-4eb7-a93a-9c540a1102ad)

Sixty-four blocks at different heights, and the road crosses them like a knight: two squares on, one to the side. One block has slipped out of line.

- **Theme:** A chess board come apart. **Difficulty:** Hard. **Id:** `checkmate`.
- **Driving:** twenty-seven right angles, climbs and drops from block to block, one gap.
- **Place:** Sixty-four wooden blocks, a game one move from its end, rows of pawns as barriers, a clock, books and coffee.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 30.72 s.
- **Limits:** None known.

### 9. 33 RPM

![33 RPM: the whole map and a moment of a race](https://github.com/user-attachments/assets/bcc5685a-01c3-422f-a900-773a47b4dfb1)

The road is the groove of a record, a spiral from the rim to the paper label. Each turn is tighter than the last, and the tone arm passes over the outer turn.

- **Theme:** A record on a turntable. **Difficulty:** Demanding. **Id:** `vinyl`.
- **Driving:** spiral groove, tightening bends, boosters, oil on the last turn.
- **Place:** Black record with a rainbow sheen, equaliser bars along the groove, dancers and floating notes, tone arm, strobe dots, meters and album covers.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 41.22 s.
- **Limits:** None known.

### 10. Nineteenth Hole

![Nineteenth Hole: the whole map and a moment of a race](https://github.com/user-attachments/assets/4e71e872-99c3-4af6-9854-650981a656d8)

A fairway three cars wider than any road. Find your own line between bunkers, ponds and golf balls, and pick a bridge over the burn.

- **Theme:** Golf links by the sea. **Difficulty:** Medium. **Id:** `nineteenth`.
- **Driving:** wide open ground, sand that slows, obstacles in the way, two narrow bridges.
- **Place:** Striped fairway, bunkers, ponds and giant balls as obstacles, a burn with two bridges, gorse, clubhouse and lighthouse.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 33.87 s, car 1 in 38.73 s, car 8 in 28.24 s.
- **Limits:** None known.

## Heavy Industry

### 11. Dockside Shuffle

![Dockside Shuffle: the whole map and a moment of a race](https://github.com/user-attachments/assets/0b554f9b-feb6-4ae2-b122-b711c36b735d)

Pick your own way through the streets of a container yard: all are equally long. Then up the ramp and over the deck of a ship.

- **Theme:** Container port. **Difficulty:** Medium. **Id:** `dockside`.
- **Driving:** a street grid with six ways through, square corners, a drive over a ship and a jump off its bow.
- **Place:** Streets between stacks of containers, gantry cranes, forklifts and trucks, a freighter whose deck is part of the road.
- **Checked:** Headless: 32 of 32 drives finished (8 cars on 4 ways); 64 of 64 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 57.12 s.
- **Limits:** The leap off the bow can lift one car (car 3) by 0.39 as it lands.

### 12. Crucible

![Crucible: the whole map and a moment of a race](https://github.com/user-attachments/assets/0ae5fb3b-2461-428d-bc71-2f45beb82269)

Round the casting pit, over the molten runner, through the rolling mill and back on a strip of steel that still glows.

- **Theme:** Steelworks. **Difficulty:** Hard. **Id:** `crucible`.
- **Driving:** a high strip that crosses the low road twice, a jump over molten steel, a wet and slippery cooling line.
- **Place:** Casting pit, ladle that pours steel, rolling mill, a glowing strip as a high road, a cooling line under water.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.9 s at a time. In the game: car 5 in 25.77 s.
- **Limits:** Dark by design; the edge of the road is told by its lights and hazard stripes.

### 13. Deepcut

![Deepcut: the whole map and a moment of a race](https://github.com/user-attachments/assets/3b094772-d567-49e8-a334-2c23cd636475)

Flat out over the conveyor bridge, then down the haul road that winds back under it three times.

- **Theme:** Open-cast copper mine. **Difficulty:** Demanding. **Id:** `deepcut`.
- **Driving:** the longest straight of the league on a bridge, a road that weaves under itself three times, a deep pit.
- **Place:** Conveyor bridge over a stepped pit, haul road below it, giant excavators, coloured terraces, a green lake at the bottom.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.2 s at a time. In the game: car 5 in 33.03 s.
- **Limits:** None known.

### 14. Motherboard

![Motherboard: the whole map and a moment of a race](https://github.com/user-attachments/assets/2ba0bac5-691f-4f27-a942-873c980ebba3)

Follow the gold trace: over a via, up the ribbon cable, along the graphics card and back under it.

- **Theme:** Inside a computer. **Difficulty:** Demanding. **Id:** `motherboard`.
- **Driving:** only 45-degree bends, two jumps, a high road that crosses above the low one.
- **Place:** Gold trace with solder points, chips and capacitors like a town, ribbon cable, graphics card with fans, a via.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.7 s at a time. In the game: car 5 in 29.72 s.
- **Limits:** None known.

### 15. Spillway

![Spillway: the whole map and a moment of a race](https://github.com/user-attachments/assets/64e7f1bf-1532-4eb3-93aa-bc44789853eb)

Over the crest of the dam, down the spillway with the water, across the river below the outlets, and all the way up again.

- **Theme:** A dam and its valley. **Difficulty:** Demanding. **Id:** `spillway`.
- **Driving:** a long fast drop, a river bridge, climbing hairpins.
- **Place:** Curved dam with reservoir and sailing boats, spillway chute, three outlets, power house, flowering pine valley with tents, and canoes on the river.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 34.39 s.
- **Limits:** None known.

## Wild Places

### 16. Caldera Run

![Caldera Run: the whole map and a moment of a race](https://github.com/user-attachments/assets/83b44ab6-5af7-491d-bd95-0df803a5dd9e)

Climb a volcano, race round the rim of its boiling crater, jump the breach and dive down beside the river of lava.

- **Theme:** Living volcano. **Difficulty:** Hard. **Id:** `caldera`.
- **Driving:** long climb, crater rim, jump over lava, hairpins, burning ground.
- **Place:** Boiling crater, breach with a fall of lava, glowing river down to a smoking sea, palm beach with huts.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 26.85 s, car 1 in 29.68 s, car 8 in 21.78 s.
- **Limits:** The ground beside the road burns, as on the original's own lava course.

### 17. Fossil Run

![Fossil Run: the whole map and a moment of a race](https://github.com/user-attachments/assets/4b95c4a8-45f5-4e0e-946d-431fc7700f40)

One sprint along the spine of a giant: out of the curled tail, over the ribs, back down the long neck and out between the teeth.

- **Theme:** Dinosaur dig on the steppe. **Difficulty:** Demanding. **Id:** `fossil`.
- **Driving:** a sprint with two ends, a jump at the broken tail, humps over the back, an ever faster neck.
- **Place:** Skeleton of a long-necked dinosaur in a dig: tail, ribs, neck and skull are the road; grid strings, tents, tarpaulins.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 21.84 s.
- **Limits:** None known.

### 18. Sporewood

![Sporewood: the whole map and a moment of a race](https://github.com/user-attachments/assets/501bfa49-c6c3-4e8b-ab84-a58341e24ec0)

A road tied in a knot under giant mushrooms: three times over a fallen trunk, three times under it.

- **Theme:** Glowing forest at night. **Difficulty:** Demanding. **Id:** `sporewood`.
- **Driving:** trefoil knot with three crossings, constant climbs and dips, long flowing bends.
- **Place:** Giant glowing mushrooms, fallen trunks as bridges, spores in the air, roots and a dark glade.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.8 s at a time. In the game: car 5 in 27.94 s.
- **Limits:** None known.

### 19. Bayou Boards

![Bayou Boards: the whole map and a moment of a race](https://github.com/user-attachments/assets/0c9fff7e-e6c5-4aec-9d58-3d57f2bbaf2b)

Six islands on one ring of boardwalks, each with a safe side and a quick side. You choose, twelve times a race.

- **Theme:** Boardwalks over a swamp. **Difficulty:** Demanding. **Id:** `bayou`.
- **Driving:** a free choice of side at every island, humped bridges, ways without rails, holes to jump, mud.
- **Place:** Boardwalks between six islands, cypress and moss, a paddle steamer aground, shacks, fireflies.
- **Checked:** Headless: 56 of 56 drives finished (8 cars on 7 ways), with 8 crashes; 112 of 112 reckless drives came back. Mostly covered for at most 0.4 s at a time. In the game: car 5 in 52.59 s.
- **Limits:** Ways without rails are meant to be fallen from: test drives count these falls as crashes.

### 20. Coral Deep

![Coral Deep: the whole map and a moment of a race](https://github.com/user-attachments/assets/917ab87f-3600-46c2-b5f1-c96a56679d8f)

Follow a sunken road round the blue hole of the octopus, over a rock arch, along the deck of a wreck and off its broken end.

- **Theme:** Sunken road on a reef. **Difficulty:** Demanding. **Id:** `coral`.
- **Driving:** full circle that crosses itself, wreck deck, jump, flowing bends.
- **Place:** Blue hole with an octopus, rock arch, wreck with a deck to drive on, coral, fish and shafts of light.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 23.61 s.
- **Limits:** One landing (car 1, off the wreck) can lift the car by 0.25.

## City Lights

### 21. Neon Cloverleaf

![Neon Cloverleaf: the whole map and a moment of a race](https://github.com/user-attachments/assets/fa2b7c4c-4491-4289-8158-18137f56a58e)

One lap takes in all four leaves of the interchange, twice over the bridge and twice below it. The light tells you which leaf you are in.

- **Theme:** Motorway at midnight. **Difficulty:** Demanding. **Id:** `cloverleaf`.
- **Driving:** four long turns to the right, two bridges crossed over and under, wet asphalt.
- **Place:** Four-leaf interchange, each leaf in its own neon, wet asphalt, a town of lit windows, diner, pond and depot.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.7 s at a time. In the game: car 5 in 29.28 s.
- **Limits:** None known.

### 22. Rooftop Relay

![Rooftop Relay: the whole map and a moment of a race](https://github.com/user-attachments/assets/f0606bb6-837c-4c93-ad3b-0a916ddacab1)

Over the roofs of an old town on washing day: three drops from house to house, past the terrace, the ball court and the pool, and a scaffold back up.

- **Theme:** Old town on washing day. **Difficulty:** Hard. **Id:** `rooftop`.
- **Driving:** three drops between roofs, a slope into a pool, a scaffold ramp, open roofs without a fixed line.
- **Place:** Pastel houses with shutters and washing lines, tiled terrace, glasshouse, ball court, pool deck and roof garden, painters' scaffold.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.6 s at a time. In the game: car 5 in 30.66 s.
- **Limits:** The roof garden is scenery: no way leads there.

### 23. Hedgerow Royale

![Hedgerow Royale: the whole map and a moment of a race](https://github.com/user-attachments/assets/9cd5a745-e950-4470-affc-fe8779b992d0)

Through a clipped hedge maze, over a canal, round the great fountain and across the roof of the palace. A gap in the first hedge is the false way.

- **Theme:** Palace garden in the morning. **Difficulty:** Demanding. **Id:** `hedgerow`.
- **Driving:** a maze of tight lanes, a round court, a long promenade on a roof, one tempting short cut.
- **Place:** Clipped hedge maze, canal with cascade and swans, fountain on a bastion, a palace whose roof is a promenade.
- **Checked:** Headless: 16 of 16 drives finished (8 cars on 2 ways); 32 of 32 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 42.90 s.
- **Limits:** None known.

### 24. Final Approach

![Final Approach: the whole map and a moment of a race](https://github.com/user-attachments/assets/5eb4e928-0cb7-4bc5-a3f5-a52e7ed886e9)

Two broad runways that cross on the ground, a dance between the gates, and a climb over the wings of a parked jumbo.

- **Theme:** Airport at sunset. **Difficulty:** Medium. **Id:** `approach`.
- **Driving:** very wide and fast straights, a level crossing with yourself, a jump off a wing.
- **Place:** Two crossing runways, gates with airliners, control tower, taxiway maze, a jumbo whose wings are ramps.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.3 s at a time. In the game: car 5 in 25.76 s.
- **Limits:** None known.

### 25. Double Dipper

![Double Dipper: the whole map and a moment of a race](https://github.com/user-attachments/assets/867c79ed-8245-47bf-8443-0da061e1f473)

Two wooden coasters race round the park in opposite waves. But are there two? One lap brings you over both.

- **Theme:** Amusement park. **Difficulty:** Demanding. **Id:** `dipper`.
- **Driving:** fifteen hills and dips, one road that goes round twice and swaps sides.
- **Place:** Twin wooden coaster on white trestles, tents, a helter-skelter, lake and crowds.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.5 s at a time. In the game: car 5 in 45.94 s, car 1 in 51.73 s, car 8 in 36.62 s.
- **Limits:** None known.

## Beyond

### 26. Orbital

![Orbital: the whole map and a moment of a race](https://github.com/user-attachments/assets/b6ad50eb-4dc7-4424-9d82-72f010ca8abb)

Weight is a rumour up here. Round the ring, out past the solar wings, and two long leaps by way of the docked ship.

- **Theme:** A station above the clouds. **Difficulty:** Hard. **Id:** `orbital`.
- **Driving:** low gravity, two floating leaps, a long ring.
- **Place:** Ring station over a planet, solar wings, truss, docked shuttle that is part of the road, asteroids.
- **Checked:** Headless: 8 of 8 drives finished, with 2 crashes; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 42.68 s.
- **Limits:** Theme 5 is the original's Moon: cars float. A leap taken askew at the bend before it misses the ship.

### 27. Skyhook Isles

![Skyhook Isles: the whole map and a moment of a race](https://github.com/user-attachments/assets/4316f8c2-547d-4199-a6e9-c9253d7368f0)

Six islands hang on chains above the clouds. Two leaps, four rope bridges, and a hole in the ring that the brave cut straight across.

- **Theme:** Islands in the sky. **Difficulty:** Hard. **Id:** `skyhook`.
- **Driving:** two long jumps, rope bridges, a climb, a short cut over a hole.
- **Place:** Six islands on chains, rope bridges, waterfalls into the clouds, windmill, balloons.
- **Checked:** Headless: 16 of 16 drives finished (8 cars on 2 ways); 32 of 32 reckless drives came back. Always in sight. In the game: car 5 in 33.96 s.
- **Limits:** Landing on the ring can lift a car by up to 0.16.

### 28. Penrose

![Penrose: the whole map and a moment of a race](https://github.com/user-attachments/assets/fd3375ca-a617-44d6-8fd5-01be84497b50)

The roof walk climbs all the way round, and after one lap you are back where you began. Do not think about it. Drive.

- **Theme:** An impossible palace. **Difficulty:** Demanding. **Id:** `penrose`.
- **Driving:** endless climb, square corners, two laps.
- **Place:** A palace whose roof walk always climbs, towers with teal domes, arcades, an impossible triangle in the court.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.7 s at a time. In the game: car 5 in 34.26 s, car 1 in 37.24 s, car 8 in 31.82 s.
- **Limits:** The seam that closes the climb works in the game, not in `mcr_race_viewer`.

### 29. Drawing Board

![Drawing Board: the whole map and a moment of a race](https://github.com/user-attachments/assets/f3a825ce-2acf-401a-9191-e65b20c32149)

Start on the drawing, race through the white card model and arrive in the finished town. Mind the part that is not built yet.

- **Theme:** Inside an architect's plan. **Difficulty:** Demanding. **Id:** `blueprint`.
- **Driving:** square spiral, line drawing that turns real, jump, wet concrete, long bridge.
- **Place:** Blue plan with chalk lines, a model of white card, a finished town in the middle, a crane, wet concrete.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Mostly covered for at most 0.7 s at a time. In the game: car 5 in 38.00 s.
- **Limits:** None known.

### 30. Clockwork

![Clockwork: the whole map and a moment of a race](https://github.com/user-attachments/assets/7dfb3ac1-dcf5-4ba4-b4cf-9e5f4bbde4a4)

Two laps on the rims of eight wheels: round the dial, down to the great wheel, over the balance and up along the spring.

- **Theme:** Inside a great clock. **Difficulty:** Expert. **Id:** `clockwork`.
- **Driving:** narrow rims, constant change of direction, drops between wheels, open edge.
- **Place:** Eight geared wheels, a dial with roman figures, balance, springs, screws and jewels.
- **Checked:** Headless: 8 of 8 drives finished; 16 of 16 reckless drives came back. Always in sight. In the game: car 5 in 50.42 s, car 1 in 55.92 s, car 8 in 44.12 s.
- **Limits:** The hardest track: rims are narrow and partly open.
<!-- catalogue: end -->
