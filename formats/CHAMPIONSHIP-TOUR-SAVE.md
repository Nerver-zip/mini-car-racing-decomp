---
title: "Championship Tour save"
summary: "ChampionshipTour.json: fields, limits, consistency checks, how Tours follow their drivers, and what happens to damaged or newer files."
category: specification
status: current
tags:
  - championship-tour
  - formats
  - enhanced
---

# Championship Tour save

`ChampionshipTour.json` holds the [Championship Tours](../docs/CHAMPIONSHIP-TOUR.md)
of all drivers of one profile. It is a format of this project, not of the
original game. It lies beside the `AsphaltDuell.ini` it belongs to and never
changes that file, which [keeps the original layout](ASPHALT-DUELL-PROFILE.md).

Implementation: [championship_tour_store.cpp](../src/app/championship_tour_store.cpp).
Tests: `championship-tour`, and `launcher-lifecycle` for backups.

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

A file is used only if every value is in its range and the campaign fits
together: every race before the next one has a line-up and a place, exactly the
leagues before the current one have a rank, `league_start` is race 0 of the
current league, and `won` agrees with the league. The limit is 8 MiB. A finished
Tour takes about 40 KB.

One wrong value rejects the whole file. The game renames it to
`ChampionshipTour.damaged-1.json` (then `-2`, and so on), says so on standard
error and starts without Tours. It never writes over progress it did not
understand.

A file with a higher `version` belongs to a newer game. It is left alone and the
mode stays closed. Raise `tour_file_version` for any change an older game would
misread.

## Tours and drivers

The original profile has no driver number, so a Tour finds its driver by name.
Among drivers of the same name, the saved `slot` decides first. A Tour whose
driver is no longer in the list stays in the file. Deleting a driver in the game
deletes the Tour.

## When it is written

After every race, and whenever the menus change screen after a purchase, a
renamed driver or a new Tour. The write replaces the file in one durable step.
The game only opens the file while the [feature](../docs/decisions/0006-CHAMPIONSHIP-TOUR.md)
is on.

The launcher copies the file with the profile before another version opens it,
and restores both together. A backup from before the first Tour leaves the
present Tours alone.

Not saved: running totals of kills, accidents and laps, which the original
does not save either, and the settings of the last Versus race.
