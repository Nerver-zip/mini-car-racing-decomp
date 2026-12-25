---
title: "Championship Tour save"
summary: "ChampionshipTour.json of the 0.4.0 betas, which the World Tour reads once and never writes: fields, limits, consistency checks, how Tours follow their drivers, and what happens to damaged or newer files."
category: specification
status: current
tags:
  - championship-tour
  - formats
  - enhanced
---

# Championship Tour save

`ChampionshipTour.json` holds the Championship Tours of the 0.4.0 betas,
for all drivers of one profile. The [World Tour](../docs/WORLD-TOUR.md) reads it once
to [take over](WORLD-TOUR-SAVE.md#from-the-championship-tour) what a player had reached. It never writes it. It is a format of this project, not of the
original game. It lies beside the `AsphaltDuell.ini` it belongs to and never
changes that file, which [keeps the original layout](ASPHALT-DUELL-PROFILE.md).

Reader: `import_championship_tour` in [save.cpp](../src/app/world_tour/save.cpp).
Tests: `world-tour-save`, with files that beta.4 wrote.

## Contents

UTF-8 JSON, one line. All numbers are whole numbers.

```json
{"format": "mini-car-racing-championship-tour", "version": 1, "tours": [
  {"driver": "Alpha", "slot": 0, "difficulty": 1, "won": false,
   "league_ranks": [2, 0, 0, 0, 0, 0, 0, 0],
   "campaign": {}, "league_start": {}, "races": []}]}
```

| Field | Range | Meaning |
| --- | --- | --- |
| `driver` | text | Driver name. The profile's single-byte letters are stored as UTF-8. |
| `slot` | 0–7 | Place in the driver list when it was saved. |
| `difficulty` | 0–2 | Easy, Medium, Hard. |
| `won` | true, false | The Moon has been won. |
| `league_ranks` | 8 × 0–8 | Final position in each league the player qualified from, else 0. |
| `campaign` | session | The campaign before its next race. |
| `league_start` | session | The campaign as it entered the current league. |
| `races` | list | Every race that is open for unranked races. |

**Session**

| Field | Range | Meaning |
| --- | --- | --- |
| `league` | 0–8 | 0 is League A, 7 the Moon. 8 only after the victory. |
| `race` | 0–9 | The next race. |
| `next_driver` | 0–64 | Cursor in the list of computer drivers. |
| `next_paint` | 0–12 | Cursor in the list of paints. |
| `random` | 32 bits | State of the campaign's random stream. |
| `points` | 8 × 0… | Points in the league, by participant. |
| `drivers` | 8 rows | Line-up, see below. |
| `purchases` | 8 lists | What each computer driver still wants to buy, as `[kind, id, level]`. Row 0 is empty. |

**Line-up.** Eight rows of 19 numbers. Row 0 is the player.

```text
driver, credits, starting slot,
model, paint, armor, special, tires, motor,
front 1 id, level, front 2 id, level, front 3 id, level,
rear id, level, extra id, level
```

`driver` is −1 for the player and 0–63 for a computer driver. The sixteen car
fields are the original's car record in its original order. They must pass the
same limits as a [saved Championship](ASPHALT-DUELL-PROFILE.md).

**Race**

| Field | Range | Meaning |
| --- | --- | --- |
| `stop` | 0–79 | League × 10 + race. |
| `place` | 0–8 | The campaign's result in the present attempt at the league, else 0. |
| `best` | 1–8 | Best place, unranked races included. |
| `drivers` | line-up | Rivals, cars and grid of the last campaign race here. |

## Checks

The import reads what it takes over and checks it against the ranges above: driver, slot,
difficulty, victory, the current league and race, the player's row of `campaign`, and `stop` and
`best` of each race. If one is wrong, or the `version` is not 1, nothing is taken over and the
World Tour starts fresh. The file stays where it is in every case.

Version 1 is the only one that was released. An older version of the game that is started later finds
its Tours as it left them. The launcher still copies the file with its backups.
