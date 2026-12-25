---
title: "World Tour save"
summary: "WorldTour.json: fields, limits, how progress survives changed content, what is taken over from ChampionshipTour.json, and what happens to damaged or newer files."
category: specification
status: current
tags:
  - world-tour
  - formats
  - enhanced
---

# World Tour save

`WorldTour.json` holds the [World Tours](../docs/WORLD-TOUR.md) of all drivers of one
profile. It is a format of this project, not of the original game. It lies beside the
`AsphaltDuell.ini` it belongs to and never changes that file, which
[keeps the original layout](ASPHALT-DUELL-PROFILE.md).

Implementation: [save.cpp](../src/app/world_tour/save.cpp). Tests: `world-tour-save`, and
`launcher-lifecycle` for backups.

## Contents

UTF-8 JSON, one line. All numbers are whole numbers.

```json
{"format": "mini-car-racing-world-tour", "version": 1, "campaigns": [
  {"driver": "Alpha", "slot": 0, "difficulty": 1, "credits": 4400, "paint": 10,
   "car": {"model": 1, "motor": 0, "armor": 0, "tires": 0,
           "front": [[0, 0], [0, 0], [0, 0]], "back": [0, 0], "special": [0, 0], "extra": [0, 0]},
   "worlds": [
     {"id": "league-a-world-1", "completed": true, "records": [
       {"configuration": "course 0, laps 4, revision 1", "races": 1, "best_place": 5,
        "race": {"ticks": 10264, "vehicle": 1, "date": 1798151181},
        "lap": {"ticks": 2462, "vehicle": 1, "date": 1798151181}}]},
     {"id": "league-a-world-2", "completed": false, "records": []}],
   "rewarded_leagues": []}]}
```

| Field | Range | Meaning |
| --- | --- | --- |
| `driver` | text | Driver name. The profile's single-byte letters are stored as UTF-8. |
| `slot` | 0–7 | Place in the driver list when it was saved. |
| `difficulty` | 0–2 | Easy, Medium, Hard. |
| `credits` | 0–99,999,999 | The campaign's money. |
| `paint` | 0–12 | Paint of the car. |
| `car` | car | Model 0–7, levels 0–5, and `[list position, level]` for each part, as in the garage. Level 0 is an empty place. |
| `worlds` | list | Every world that has been open. An entry never goes away. |
| `rewarded_leagues` | list of ids | Leagues whose bonus was paid. |

**World**

| Field | Range | Meaning |
| --- | --- | --- |
| `id` | text | The world's id in the [definition](../src/app/world_tour/content.cpp). |
| `completed` | true, false | Its goal was reached once. |
| `records` | list | One for each race configuration that was driven there. |

**Record**

| Field | Range | Meaning |
| --- | --- | --- |
| `configuration` | text | Course, laps and revision. Only equal texts are compared. |
| `races` | 0… | Races driven to the end. |
| `best_place` | 0–8 | 0 for none. |
| `race`, `lap` | optional | Best time in [ticks](DRIVER-STATISTICS-SAVE.md) of 1/120 second, with car model and date if known. |

## When the content changes

A save names worlds and leagues, never their position.

- A league that is added at the end opens for everyone who has completed the one
  before it. Nothing in the save needs to change.
- A world that is moved, or a new world before it, does not close what was open: an
  entry in `worlds` is open for good.
- A world that a later version no longer has stays in the file and is written back.
- A league in `rewarded_leagues` is never paid again and stays complete, even if it gets
  another world.
- If the course, the laps or the `revision` of a world change, its record starts anew
  beside the old one.

## Checks

A file is used only if every value is in its range, no id appears twice and the car is one
that the garage could have sold. The limit is 8 MiB. A finished campaign takes about
10 KB.

One wrong value rejects the whole file. The game renames it to
`WorldTour.damaged-1.json` (then `-2`, and so on) and says so on standard error. It never
writes over progress it did not understand. A file with a higher `version` belongs to a newer
game. It is left alone and the mode stays closed. The same happens when a damaged file
cannot be renamed.

## From the Championship Tour

If there is no `WorldTour.json`, the game reads
[`ChampionshipTour.json`](CHAMPIONSHIP-TOUR-SAVE.md) version 1. It never changes that file.
The same file always gives the same campaigns.

| World Tour | Comes from |
| --- | --- |
| `credits`, `car`, `paint` | The player's row in `campaign`. In a league under way, prize money won in it is included. |
| `difficulty` | `difficulty` |
| Completed worlds | All of the leagues before the current one. In the current league, stages whose `best` reaches the world's goal. |
| Completed leagues | Leagues with five completed worlds. They enter `rewarded_leagues`, so their bonus is not paid later. |
| `best_place` | The better of the stage's two rounds. |
| `races` | 0. The old file does not say how often a stage was driven. |
| Best times | The driver's [statistics](DRIVER-STATISTICS-SAVE.md), if their best time on that course and distance is from the Tour. |

**Not taken over:** points, league positions, rivals, the state at the start of a league and
the random stream. Times are missing if the statistics were off, or if the driver was faster on
that course in another mode.

The World Tour is written at the next change. From then on the old file is not read again.

## Campaigns and drivers

The original profile has no driver number, so a campaign finds its driver by name. Among
drivers of the same name, the saved `slot` decides first. A campaign whose driver is no
longer in the list stays in the file. Deleting a driver in the game deletes the campaign.

## When it is written

After every race that was driven to the end, and whenever the menus change screen after a
purchase, a renamed driver or a new campaign. The write replaces the file in one durable
step. The game only opens the file while the
[feature](../docs/decisions/0009-WORLD-TOUR.md) is on.

The launcher copies the file with the profile before another version opens it, and restores
both together. A backup from before the first World Tour leaves the present one alone.
