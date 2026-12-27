---
title: "ADR-0009: World Tour as a campaign of its own"
summary: "Why the World Tour left the Championship's lifecycle, what a race reports to it, leagues and worlds as data, permanent progress, its economy, records and save, and how to add a league."
category: decision
status: current
tags:
  - world-tour
  - architecture
  - enhanced
---

# ADR-0009: World Tour as a campaign of its own

World Tour is **new behavior**, not a reconstruction. It replaces the Championship Tour of
[ADR-0006](0006-CHAMPIONSHIP-TOUR.md), whose map, pictures and feature switch it keeps.
The [player guide](../WORLD-TOUR.md) describes it from the outside, the
[report](../MCRE-05-REPORT.md) says what was checked.

## Why it left the Championship

The Championship Tour held a `ChampionshipSession` and followed its rules: ten races, points,
qualification, and a league that starts again when the player fails. Open worlds that stay
completed contradict every one of them. Keeping both in one session would have meant asking
"is this a Tour?" at each step of the original campaign.

So the two modes now share the race and nothing above it.

| Part | Championship | World Tour |
| --- | --- | --- |
| Lifecycle, money, victory and defeat | `ChampionshipSession`, unchanged | [`world_tour::Campaign`](../../include/mcr/app/world_tour/campaign.hpp) |
| What comes next | Rounds and points | [Content](../../src/app/world_tour/content.cpp): leagues and worlds |
| Opponents | Drivers who earn and buy | Fixed for each world |
| Screens after a race | Results, rating, New League, GAME OVER, ending | World result, League completed |
| Save | The original profile | [`WorldTour.json`](../../formats/WORLD-TOUR-SAVE.md) |
| Race, cars, computer drivers, garage | Shared | Shared |

`ChampionshipSession` lost its Tour members and has no branch for the World Tour.

## What a race reports

A race does not know which campaign it belongs to.

- [`CircuitRace`](../../include/mcr/app/circuit_race.hpp) is what goes in: eight drivers
  with their cars, difficulty, laps and places. The race setup reads it through a
  `CircuitGrid`, for a Championship session as for a world.
- [`RaceOutcome`](../../include/mcr/app/race_outcome.hpp) is what comes out: whether the
  player reached the finish, place, times and earnings.
- [`settle`](../../src/app/world_tour/campaign.cpp) turns an outcome into progress, money and
  records, in one step on a copy that replaces the campaign when it is done.

`RaceSession` seals the world into the launch and accepts each launch once. The result
screens show a finished `Settlement`; no button on them can pay or unlock anything.

## Rules

| Question | Policy | Why |
| --- | --- | --- |
| When does a race count? | When the player has crossed the finish line. | From then on the place cannot change. |
| Cancel, restart, a closed window before the finish | Nothing is kept, statistics included. | The player decided not to drive this race. |
| A finished race that misses the goal | Records and statistics yes, money no. | It was a real race, but the goal is what is paid for. |
| A destroyed car | It is put back on the road, as in every race. No race ends by it. | Shared rules. |
| Can progress be lost? | No. Nothing in the rules takes a completed or open world away. | The point of the mode. |
| Do opponents follow the player? | No. | An upgrade must be worth something, and a world must be the same for everyone. |
| How are opponents equipped? | By the original's own rules for their budget, which is never below the 11,500 of the Championship. One that cannot pay for the weapon it has drawn draws again. | A driver saves for its weapon first. In the Championship it can buy that a race later, but here it has only one race and would stay unarmed. |
| Difficulty | Chosen once, as in the Championship. It sets how well the computer drives. | The original's own setting. |

The pause box has **Start again**, like Time Trial. It drops what the statistics had
counted.

**Closing the window after the finish** still counts the race. The others drive on for five
seconds before the results appear, and the result is already certain then.

## Leagues and worlds are data

[`Content`](../../include/mcr/app/world_tour/content.hpp) lists leagues and their worlds. A
world names its course, laps, opponents, goal and rewards. Menus, map, rules, save and
statistics loop over that list. None has a number of leagues or worlds of its own, and
the eight leagues are not special.

`problems()` checks a definition: ids that are unique and well formed, courses, laps, goals
that can be reached, opponents who can afford a car and a weapon, and rewards in range. A test runs it on the
shipped content.

A goal is a small tagged value with two kinds, *finish* and *place*. A new kind needs a line in
`met`, one in `objective_text` and one in `objective_label`, and the compiler names the
places. There is no mission engine, because there are no missions yet.

### Adding a league

1. Add an entry to `league_rows`, or build a `League` as the
   [test league](../../tests/world_tour/extra_league.hpp) does.
2. Give it new ids. Never reuse or rename a published id: saves refer to it.
3. Choose a picture, and places for the signs if it is not one of the first eight.
4. Raise `revision` when a published world's race changes in a way that makes old times unfair.
5. Run `world-tour-rules` and `world-tour-screens`, and the
   [balance lab](../../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md).

A game built with `-DMCR_WORLD_TOUR_TEST_LEAGUE=ON` has a ninth league of three worlds with
other laps. It shows that this is all there is to do. The build refuses the option together with the
release keys.

## Identity and permanence

A save refers to worlds by id and keeps every world that has been open. This decides what
happens when the content changes: see
[the format](../../formats/WORLD-TOUR-SAVE.md#when-the-content-changes). A driver who has
completed everything finds a new league open at once.

A league counts as completed once its bonus was paid. A sixth world added to it later is open,
but does not take the league back.

## Economy

The numbers are in one table in `content.cpp`. They were chosen with a
[simulation of whole campaigns](../../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md).

- **First time:** what the original pays for the race, and a fixed reward for the world.
- **Again:** a quarter of both. The share of the race alone, about 50 to 400, was too little to
  buy anything with.
- **League:** its bonus, once.
- **Goal missed:** nothing. No loan, consolation prize or cooldown: since any completed world can
  be raced again and the first only asks to finish, there is always a way to earn.

The reward does not depend on the place. Prize money does, so good drivers earn more, but
the gap stays small enough for both to meet the same opponents.

## Records and statistics

Records belong to the campaign: per world and race configuration, with car and date. The
[Driver Statistics](0008-DRIVER-STATISTICS.md) go on counting races by course and mode, over
all campaigns of a driver. Money of the World Tour is settled at once, since nothing takes it
back. Rewards are a new number, and only a file that has one is written as version 2,
so that older versions can read all others.

The finish time and best lap come from a [clock](../../include/mcr/app/lap_clock.hpp) that
looks at the player's lap number once per tick. It reads the simulation and changes nothing.

## The way in: Single Player

The original's Single Player screen has three buttons in a row. World Tour first added two more
above them. The row then asked two questions at once, which mode and whether to go on, and every further
mode would have added two buttons.

While World Tour is on, the game shows [a screen of its own](../../include/mcr/app/mode_menu.hpp)
instead:

- **The left asks for the mode**, in the window of the driver picker that comes before it. There is room
  for six.
- **The right belongs to the mode**: a picture, what it is, the progress in it, and only the buttons it
  offers. *Continue* appears with a saved game, and has the focus when the screen opens.
- **There is no Ok.** A button says what it does, and the line at the bottom adds the rest.
- **Up and down always change the mode**, also from the buttons on the right, so that one key and Enter
  reach every mode.

The pictures are parts of the original's own menu backgrounds (DAT 142 and 150) and of the World Tour's Earth.
They are cut out of files the player has, and none is stored here.

The screen changes no rule. Its buttons set the same choice as before and go through the same code
as the original's Ok, so saves, questions and races stay the same. Without World Tour, and in Classic, the
original's screen appears as before, now without any addition.

A new mode needs an entry in `SinglePlayerMode`, its name in `add_modes`, a card in
[`modes.cpp`](../../src/app/frontend/screens/modes.cpp) and a picture in `Menu::update_modes`.

## Names that stayed

| Name | Why |
| --- | --- |
| Feature key `championship-tour` | It is in the players' settings. Their choice keeps its meaning. |
| Asset package `championship-tour` 1.0.0 | The pictures are the same. A new name would be a new download and a new signed release. |
| Statistics modes `tour` and `tour-unranked` | They are in the players' files. They are now shown as *World Tour* and *World Tour again*. |

## Considered and not chosen

- **Adapting `ChampionshipTour`.** Its save holds a whole session with points, purchases and a
  random stream. All of it would have to be kept consistent without being used.
- **Converting the old file in place.** An older version of the game could not
  read it any more. It is imported and left alone instead.
- **Opponents who keep what they earn**, as in the original. After a hundred replays their
  cars would depend on how often the player raced.
- **Paying for a missed goal.** The simulation showed no need for it.
- **A general mission system.** Two kinds of goals do not need one.

## Multiplayer

World Tour has one human driver. It changes nothing in split screen or in the
[LAN protocol](../../formats/NATIVE-LAN.md).

## Consequences

- A change to the original's prize money or cars changes the World Tour's balance too.
  The lab measures it again.
- Changing the shared race setup needs the tests of both modes.
- A World Tour picture is never evidence for the original.
