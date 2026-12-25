---
title: "ADR-0006: Championship Tour beside the original Championship"
summary: "Replaced by ADR-0009, World Tour. Why the Championship Tour of the 0.4.0 betas reused the original campaign rules, how replays are kept out of the economy, its own save, the original menu parts, generated scenery, and the multiplayer boundary."
category: decision
status: superseded
tags:
  - championship-tour
  - architecture
  - enhanced
---

# ADR-0006: Championship Tour beside the original Championship

> **Replaced by [ADR-0009](0009-WORLD-TOUR.md).** The Tour no longer follows the Championship's
> rules. What is said here about the map, the scenery, the feature switch and the original menu
> parts still holds. Names of source files are those of the 0.4.0 betas.

Championship Tour is **new behavior**, not a reconstruction. It adds a map, open
races and progress after every race to the Championship. The
[player guide](../WORLD-TOUR.md) of its successor describes it from the outside,
the [report](../MCRE-03-REPORT.md) says what was checked.

## What the original does

Established in earlier milestones and kept:

- Eight leagues (A to G and the Moon) of ten races on five courses each, four
  laps, eight drivers ([campaign evidence](../MCR-15-CHAMPIONSHIP-REPORT.md)).
- Points by place (1000, 600, 400, 300, 200, 100, 0, 0). Prize money by place
  (1600 down to 200) plus kills, bonuses and lapping.
- After ten races the best 4 (Easy), 3 (Medium, Hard) or 1 (Moon) go on.
- The game saves only on promotion. Without qualification it is over.
- No damage is carried from one Championship race to the next.

Everything below is a design decision of this project.

## The campaign is the original session

`ChampionshipTour` holds an
ordinary `ChampionshipSession`. Preparation, races, settlement, qualification and
promotion run the same code as the original mode, so there is no second set of
rules that could drift. The Tour adds only what the original forgets: the line-up
of every race it has driven, places, league positions, and the state at the start
of the league.

A race is in one of these states:

| State | Lamp | Can be started | Counts |
| --- | --- | --- | --- |
| Locked | dark plate | no | |
| Next campaign race | blinking | yes | points, money, progress |
| Driven in this attempt | green, with place | yes | unranked only |
| Driven in an earlier attempt at a league that starts again | dark lamp | yes | unranked only, until the campaign reaches it |

Leagues are locked, current or completed. After a failed qualification the league
is current again and has no places.

## Only the next campaign race pays

| Question | Policy | Why |
| --- | --- | --- |
| Which races pay? | Only the next campaign race, once. | Each race pays once per attempt, as in the original. Replays cannot be farmed. |
| Unranked results | The table shows finishing order, kills and accidents, with zero money and points. | The result is interesting. A sum that is not paid would mislead. |
| Bonuses (kills, lapping, extras) | None in unranked races. | They are part of the same settlement. |
| Cancelling a campaign race | The present order counts. | Original rule. |
| Cancelling an unranked race | Nothing happens. | There is nothing to lose. |
| Closing the window, or a race that fails to start | The race was not driven. | A crash must not cost a result, and nothing is paid. |
| Failed qualification | Car, money, points and rivals return to the start of the league. The random stream goes on. | Keeping the money would make failing on purpose profitable. The next attempt is not a copy of the last. |
| Repairs | None needed. | The original carries no damage between Championship races. |

**The rule lives in the settlement, not in the menu.** `RaceSession::prepare`
decides from the Tour itself what a race is worth and seals that into the launch.
`complete` consumes a launch once. An unranked race runs on its own copy of
the session, which is thrown away: there is no path from its result to the
campaign's ledger. A menu bug could open the wrong race, but could not pay for it.

## Rivals of a replay

An unranked race uses the recorded line-up: the same drivers, cars and grid, at the
campaign's difficulty. It fits the league, not the player's present car, so an
old league becomes easy with a strong car. The player drives the car they own.
Pickups and the drivers' decisions are drawn anew. Freezing them would turn a race
into a recording.

## A separate save

The original profile has one Championship slot per driver and no room for 80
races. The Tour has [its own file](../../formats/CHAMPIONSHIP-TOUR-SAVE.md) beside
the profile. No original save is read, converted or changed by it. The one field
both share is the driver's last paint color, which every mode stores.

The Tour is saved after every race. A map that shows progress and then forgets
it would be wrong. The original saves at promotion because its save has no field
for the race.

## One switch

`championship-tour` is an entry of the [feature registry](0005-ENHANCED.md), on by
default in Enhanced. It never runs in Classic. The launcher shows the switch
without new code. While it is off, the menus have the original controls, and neither the
Tour file nor the pictures are opened. The game reads the switch once at startup.

The pictures are not part of the game program. They come in an
[asset package](0007-ASSET-PACKAGES.md) of their own. If it is missing, the menu
still offers the Tour, so that a player with a Tour under way does not think it is lost.
**Ok** then shows "Championship Tour is not installed! See the launcher!".

## Five stages, two rounds

Course `league * 5 + race % 5` is used by the original, so races 6 to 10 of a league
repeat its first five stages. The league screen says so: five signs, and two of the
original's radio buttons for the rounds. The road is a closed circuit, since the
second round passes the same stages again.

Choosing the other round keeps the stage. If that race is still locked, the race
that continues the campaign is chosen. The number of a race stays 0 to 9 in the
rules and in the save, so neither knows about rounds.

The Moon has no sign until its first race is open. A dark plate would give
away the end of the journey.

An earlier version showed the player's car on the map and drove it from sign to sign.
It was removed on the owner's wish. The blinking lamp shows where the campaign goes
on, and the dots show how far it has come.

## Original parts, new scenery

The screens are built from what the original draws: its buttons, radio lamps, metal
plates, fonts, sounds and the routes of its course maps. Buttons are in the places of
the original game menu. These parts are cut from the player's own files
while the game runs. None is in this repository.

New are the Earth with the Moon, seven league landscapes and the lunar surface. A
[small program](../../tools/tour_art/README.md) computes them from formulas, without
any source image. The same program writes the list of the places, which travels with
the pictures, so that every sign stands at its stage.

The texts are new and follow the original's: a name and a few words, such as
"League C. 9 of 10 races. Best 3 qualify!". Rules are explained in the player guide, not
on the screen.

The course map of the game menu draws its route in front of a landscape. On the
league screen that landscape looked like a window into another world. Here the
route is drawn on a pane of dark frosted glass: the league's own picture, blurred.
The line is lighter than the original's, so that it can be read there. Its shape, its
speed and its blue part are the original's.

A league's landscape follows its stages. Each of the five regions has the
country of the stage driven there: grass, desert, ice, lava, rock or the Moon. That was
read off the 40 original courses. Where a stage has something to remember it by, a
model of it stands in the region: the red suspension bridge, the mission, the
lighthouse, the landing ships. The models are described by formulas of
our own. They are reminders, not copies, and a few, such as the volcanoes and the
base on the Moon, were invented for stages without a sight of their own. Other
stages have open country.

The road is what the eye follows, so it stays in sight all the way round. No building
stands on it, hides it or throws a shadow on it, and there is no tunnel, although one
of the stages has one. The art tool
[checks this](../../tools/tour_art/README.md#the-road-stays-clear).

Considered and not chosen:

- **A list or a grid of levels.** It works, but shows no journey, and is
  not from this game.
- **The original stages on the landscape**, drawn small from the player's files. This
  was built and looked at. The circuits looked pasted on: they have their own light,
  angle and scale, and their edges stayed visible.
- **Pictures from an image model.** Their origin and licence are harder to
  document, and signs and stages would have to be aligned by hand.

## Multiplayer

A Tour has one human driver. Local split screen and LAN use the same
`ChampionshipSession`, but three questions need answers first: whose progress a
shared Tour is, what happens when one of several drivers fails to qualify, and how
peers agree on an unranked race's line-up. The Tour leaves the
[LAN protocol](../../formats/NATIVE-LAN.md) unchanged. `ChampionshipTour::begin`
refuses more than one player, so an unsupported session cannot arise by accident.
The file and the race records do not depend on the number of human drivers, except
that row 0 is the player.

## Consequences

- A change to the original Championship rules changes the Tour too. That is
  intended.
- A Tour picture is never evidence for the original.
- Extra modes on the map can reuse `TourAccess` and the unranked path. Nothing
  has been generalized for them yet.
