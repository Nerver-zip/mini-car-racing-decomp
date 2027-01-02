---
title: "Glacial and volcanic circuits"
summary: "Ten circuits for solo Time Trials, five of ice and five of lava: how to build and start them, what each one is about, measured times, and how to change one."
category: guide
status: current
tags:
  - tracks
  - time-trial
  - lighting
---

# Glacial and volcanic circuits

Ten circuits made with the [Track Studio](TRACK-STUDIO.md) for two new leagues of five stages each,
01 to 05 on snow and 06 to 10 on volcanic ground. Each league gets harder from stage to stage. Road,
ground, barriers, traps and set pieces follow the league courses of the original (courses 0 to 34 of
its DAT); the Fun Mode arenas were not used as a reference, and no rule of the game was added.

The championship itself does not exist yet. Until then the circuits are played as solo Time Trials
from a local folder, like the Classic and After Dark circuits. No menu, campaign or saved game knows
them. Six of them run at night with the [dynamic lighting](DYNAMIC-LIGHTING.md) of Enhanced.

## Play

```sh
cmake --preset release
cmake --build --preset release --target mcr_race_viewer glacial-trials volcanic-trials
tools/elements/trial.sh
```

The selector lists both collections. `--glacial` or `--volcanic` shows one of them, and a number
starts that circuit at once: `tools/elements/trial.sh 9`. It uses the local Asphalt Duell DAT and EXE,
or reads both from `MCR_DISC`. Names, laps and difficulty come from the file that is rendered with
each circuit. Rendering takes some minutes for each one; `MCR_ELEMENTS_SAMPLES` trades time for grain.

## The circuits

| | Circuit | Time | Difficulty | Laps | Race, fastest to slowest car | Longest flight |
| --- | --- | --- | --- | --- | --- | --- |
| 01 | Firn Meadow | day | 1 | 2 | 39.8 to 58.6 s, 41.6 to 60.9 s by the other way | 0.6 s |
| 02 | Serac Steps | day | 2 | 2 | 48.5 to 66.2 s | 0.5 s |
| 03 | Whiteout Coil | night | 3 | 2 | 53.2 to 74.3 s, 54.3 to 75.9 s by the other way | 0.5 s |
| 04 | Frostgate Pass | night | 4 | 1 | 28.9 to 41.6 s | 0.6 s |
| 05 | Humpback Gorge | night | 5 | 2 | 66.2 to 94.1 s | 1.1 s |
| 06 | Cinder Drop | day | 1 | 2 | 45.3 to 63.8 s | 0.8 s |
| 07 | Devil's Kettle | dusk | 2 | 2 | 41.2 to 57.4 s, 39.0 to 54.1 s by the other way | 0.9 s |
| 08 | Anvil Ridge | night | 3 | 2 | 57.5 to 78.2 s | 0.6 s |
| 09 | Obsidian Braid | night | 4 | 2 | 44.6 to 59.5 s, 45.3 to 61.0 s by the other way | 0.6 s |
| 10 | Scorpion Rift | night | 5 | 1 | 37.5 to 51.8 s | 0.8 s |

Times are from the driving test, for the whole race, with engine and tires at level 2, as in Time
Trial. The longest flight is that of the fastest car.

Each circuit has one thing that no other one has. All of them come from the original, where they are
spread over many courses.

### Glacial

**01 Firn Meadow.** Long sweepers round two lakes, each one after a tight corner that wants the brakes,
a steel suspension bridge and one drop. At the far end the road parts: the inner way is shorter and has
two ice traps, the outer one is clear and has boosters.

**02 Serac Steps.** The road climbs a cliff in three steps, turns under ribs of concrete, and comes
down the other side with a drop between every pair of bends. Each drop ends just before the next bend
begins, so the brakes matter in the air already.

**03 Whiteout Coil.** A square spiral at night. Its corners get tighter as the road winds inwards. It
drops a level and leaves below the bridge that it came in on, through a covered gallery. The way back is
a narrow ribbon between banks of rough snow. Halfway round the spiral a loop leads past two ice traps.

**04 Frostgate Pass.** One lap over a mountain pass: the road climbs through three levels, each above
the last, between walls of black rock. Then one long straight plunges back below all three bridges.

**05 Humpback Gorge.** The longest one. Three bridges of red brick carry the road over itself, and
each is a hump that throws the cars. The fastest car is in the air for a second at a time.

### Volcanic

**06 Cinder Drop.** A long boosted bridge over a stream of lava, then a lip and one big drop onto a
wide road that forgives a bad landing. Broad, fast bends on one side of the bridge, and on the other
one a tight S above a lava pool.

**07 Devil's Kettle.** Late in the day, round a crater. A bridge cuts across the lava lake: it saves one
second a lap and has three magma traps. On the far side boosters lead over a table top.

**08 Anvil Ridge.** Two loops joined by a ridge. On the way down the ridge the road rolls like a wave,
and a fast car hops from crest to crest. Then boosters lead through concrete ribs to the horn of the
anvil, a hairpin with an S behind it: brake early, or burn on the outside.

**09 Obsidian Braid.** Two strands of road twisted round each other: a slalom on the upper strand, a
drop, and the same slalom back below it. The strands cross four times, with lava in every eye. A loop
near the end leads round two magma traps.

**10 Scorpion Rift.** One lap on a net of bridges. It dives below two of them through two S-bends,
climbs to the top deck, turns through a last tight S up there, and leaps with boosters over the lava in
the rift. The road on the other side falls away like the car does, which takes the landing.

### Two players to twelve

The roads are as wide as those of the After Dark circuits: 1.06 to 1.32 units, where the original has
1.00 on average. The start has room for twelve cars, in three rows of four, and `mcr_elements` refuses
a circuit where one of these places is not on the road. The game itself starts at most eight cars
today, and the `.course` file holds eight places. A race of twelve is therefore untested.

## Surfaces and hazards

| | What it does | Where |
| --- | --- | --- |
| Ember ground | Slows the car, makes it hop, and takes 2 health at a time | outside of bends, 06 to 10 |
| Magma trap | 20 health | 06 to 10 |
| Rough snow | Slows the car | outside of bends, 01 to 05 |
| Ice trap | The car spins | 01 to 05 |
| Oil, glue | As in the original | one in each of 01, 03, 04 and 05 |
| Boosters | As in the original | most circuits |

Every trap lies in one lane and leaves the other free. Lakes of water and lava are scenery. They
always lie behind a wall or below the road.

### What the original does

Counted in the local `datfile.dat` (SHA-256 `0ee5d9ef…`), league courses 0 to 34, all observed:

- **Magma** is record type 2, a red splash on the road. Only courses of theme 9 have it: 9, 24 and
  30, with two to eight each. The 20 damage is the rule that
  [MCR-10](MCR-10-TIME-TRIAL-REPORT.md) measured for that type.
- **Ice** is record type 5, a larger blue splash. Only snow courses (theme 1) have it: 13, 15, 17, 21,
  25, 26 and 32, with one to five each. It sets the spin that the same report describes.
- **Oil and glue** are small pointed splashes, black and ochre. No course of theme 9 has either, so the
  volcanic circuits have none.
- **Ember ground** is flagged ground on theme 9, drawn as dark gravel with live coals between the edge
  line and the rail. It lies as broad crescents on the bends and covers up to 23 % of the drivable
  area (course 24). [The rule](../analysis/evidence/MCR-10-VOLCANIC-SURFACE.md) was verified before.
- **Lines:** 83 % of all straights run along the two diagonals of the picture, the steepest road has a
  slope of .33, and a lap is 38 to 150 units long. The ten circuits keep to all three.
- **Scenery:** the snow courses have combed snow with bare patches, black rock, navy lakes, boards of
  sponsors, snowmen and no trees. Set pieces are an orange-red suspension bridge (26, 13), a viaduct of
  red brick (32), concrete ribs (15, 23) and a covered gallery (23). Volcanic courses have nearly black
  ground with thin glowing strokes, lava in bowls, dead trees, stone walls, green boards, a suspension
  bridge (27) and ribs (30).
- **Edges:** the barrier changes along a lap. Concrete with a kerb, a low wall with posts, walls of
  field stones, and open railings on bridges and above deep ground follow each other. So they do here:
  railings where the ground falls off, stones where a circuit asks for them.

The ten circuits use the same records and the same rules, and only these pieces. All pictures are
rendered from code in this repository. Nothing was copied from the original's own pictures.

### How they drive, next to the original

`tools/elements/pace.py` lets the same seven computer drivers race on any circuits and measures the
rhythm. A driver slows down by a fifth, or the road changes its direction, so many times in a minute:

| | Slows down | Changes of direction | Longest dull stretch | Mean speed |
| --- | --- | --- | --- | --- |
| League courses 0 to 34, middle 80 % | 7.4 to 12.7 | 11.5 to 19.9 | 2.6 to 5.9 s | 2.0 to 2.3 |
| Their median | 10.1 | 14.1 | 4.4 s | 2.1 |
| 01 | 7.9 | 17.8 | 3.4 s | 2.1 |
| 02 | 10.8 | 15.0 | 3.3 s | 2.1 |
| 03 | 8.2 | 15.7 | 4.1 s | 2.2 |
| 04 | 9.0 | 15.7 | 5.8 s | 2.4 |
| 05 | 9.5 | 14.1 | 3.8 s | 2.2 |
| 06 | 8.0 | 14.7 | 2.8 s | 2.2 |
| 07 | 9.2 | 12.2 | 4.1 s | 2.4 |
| 08 | 8.1 | 12.9 | 4.3 s | 2.3 |
| 09 | 8.1 | 20.3 | 2.5 s | 2.2 |
| 10 | 9.1 | 16.9 | 4.9 s | 2.2 |

The first layouts of 01, 06, 08 and 10 slowed drivers less often than nine out of ten league courses:
they were plain. All ten now lie inside the range of the league courses on all four numbers, and
inside its middle 80 % on the first two, except that 09 changes direction a little more often. Smaller
radii alone hardly helped, because a wide road lets a driver cut a single corner. S-bends and hairpins
did. The numbers describe computer drivers. Whether a circuit is fun is for people to say, and nobody
has driven these by hand yet.

## Health on volcanic ground

On the outside of the bends the ember ground is up to 0.46 units wide, almost half the road. Running
wide there costs speed and health, but the car stays on its feet and can return. Elsewhere only a
narrow strip of it lies before the barrier. On a clean line every car keeps at least 80 % of its
health, which the driving check enforces.

## By night

Circuits 03, 04, 05, 08, 09 and 10 bring a `.lighting.json` and a `.gbuf` file, which Enhanced finds
beside the course. What to look for:

- **Snow** scatters the headlights softly and keeps its blue moonlight beside the beam.
- **Lakes** mirror them: streaks that move with the car, and almost nothing from the side.
- **Lava** lights what is near it. The light on road, walls and rock is computed when the circuit is
  rendered. Each pool is also a live light for the bodywork of passing cars. It does not flicker.
- **Scorched ground** stays dark between its glowing strokes until a beam gives it an edge.

Without the two files, or with `--no-lighting`, the circuits show the picture as it was rendered. It
is bright enough to drive.

## Code

| Path | What it holds |
| --- | --- |
| `tools/elements/glacial`, `tools/elements/volcanic` | One file for each circuit: layout, then scenery |
| `tools/elements/course.*` | Outlines from corners on the grid of the original, ramps and humps by corner, forks, the start |
| `tools/elements/terrain.*` | The ground: its height between the roads, bowls with lakes or lava, cliffs |
| `tools/elements/matter.*` | How snow, rock, ice, scorched ground and lava look |
| `tools/elements/site.*` | Day and night, paving, walls, bridges, ribs, gallery, signs, lamps, posters, small things |
| `tools/elements/trial.sh`, `check.cmake` | The selector, and the limits of the driving check |
| `tools/elements/pace.py` | The rhythm of a race, next to the league courses |

`mcr_elements` takes the same commands as `mcr_track_studio` (see
[the check list](TRACK-STUDIO.md#check-list)), with names such as `glacial03`.

The circuits use three additions to the Track Studio. Circuits without them render as before:

- A material can be `thin`. Poles and guard rails then stay in the picture but leave the height map
  that the headlights walk through, where they would stand as walls on everything behind them.
- Where one way of a split is more than 1.2 times as long as the other (01, 03 and 09), its lines
  stand closer together. Otherwise opponents lose the way there and drive at the wall.
- `paint_records(work, true)` draws oil and glue as the pointed splashes of the original.

Lessons from building them are in the skills `track-circuit-design` (ramps, boosters, landings, forks),
`track-terrain-dressing` (what belongs to which theme, lava by night) and `track-quality-audit`
(health).

## Tried and dropped

- Outlines of objects such as a key or an anchor. They read as drawings, not as race tracks.
- Roads of ice or mud and springs. The port knows such surfaces, but no league course has them.
- Jumps over a gap without a road. The original always keeps a road below the flight.
- Landmarks in the manner of Off the Road, such as harbours, foundries and villages.
- Fir trees on the snow courses, and ice traps on volcanoes.
- Even strips of rough ground beside the whole road. The original has crescents outside the bends.
- A jump that begins close to a bridge. The game puts a car that flies less than .1 below a bridge on
  top of it. `plan` now names such places.
- A booster at the top of the plunge in 04. It threw cars sideways over the wall, onto the bridge.
- Boosters just before a bend. Fast cars lost up to half of their health against the wall behind it.

After changing a circuit, run `glacial-trials-check` or `volcanic-trials-check`. They drive every route
with all eight cars and fail on a crash, a wall, a missing finish or an unplanned flight.
