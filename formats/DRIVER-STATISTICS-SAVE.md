---
title: "Driver Statistics save"
summary: "DriverStats.json: fields, limits, checks, how histories find their drivers again, writing, concurrency, and damaged or newer files."
category: specification
status: current
tags:
  - driver-statistics
  - formats
  - enhanced
---

# Driver Statistics save

`DriverStats.json` holds the [Driver Statistics](../docs/DRIVER-STATISTICS.md) of one
profile. It is a format of this project, not of the original game. It lies beside the
`AsphaltDuell.ini` it belongs to and never changes that file, which
[keeps the original layout](ASPHALT-DUELL-PROFILE.md).

Implementation: [driver_stats_store.cpp](../src/app/driver_stats_store.cpp).
Tests: `stats-store`, `stats-keeper`, and `launcher-lifecycle` for backups.

## Contents

UTF-8 JSON, one line. All numbers are whole numbers from 0 to 2^53 − 1.

```json
{"format": "mini-car-racing-driver-statistics", "version": 1,
 "commits": ["0123456789abcdef0123456789abcdef"],
 "drivers": [{"slot": 0, "name": "Alpha", "record": "…64 hex digits…",
              "emblem": true, "history": {}}],
 "unclaimed": [{"name": "Bravo", "history": {}}]}
```

| Field | Limit | Meaning |
| --- | --- | --- |
| `version` | 1 or 2 | See [versions](#versions) |
| `commits` | last 32 | Random number of each write, 32 hex digits |
| `drivers` | 8 | The drivers of the profile when it was last written |
| `slot` | 0–7 | Place in the list, once each |
| `name` | 1–16 letters | The profile's single-byte letters as UTF-8 |
| `record` | SHA-256 | Checksum of the driver's 740 bytes in the profile |
| `emblem` | true, false | The driver had chosen an emblem |
| `unclaimed` | 64 | Histories without a driver. The one not played for the longest time leaves first |

**History**

| Field | Contents |
| --- | --- |
| `id` | 32 hex digits, random, unique in the file |
| `since` | When counting began, in seconds since 1970 |
| `totals` | Numbers of the whole career |
| `places` | 8 numbers: how often each final place |
| `race_wins`, `match_wins` | Series of wins, see below |
| `modes`, `vehicles`, `courses`, `arenas` | Rows with the same fields each |
| `weapons` | Rows with `uses`, `hits`, `kills`, `damage` |
| `campaigns` | Rows with `started`, `qualified`, `failed`, `won` |
| `money` | `settled`, `lost`, and `pending` by campaign. `rewards` in version 2 only |
| `times` | Up to 1,024 personal bests |

The [reference](../docs/DRIVER-STATISTICS-REFERENCE.md) defines every number under the same key.
A zero is left out, and so is a row of zeros.

| Rows | Keys |
| --- | --- |
| `modes` | `time-trial`, `versus`, `championship`, `split-championship`, `tour`, `tour-unranked`, `lan-versus`, `lan-championship`, `lan-deathmatch`, `lan-capture-flag`, `lan-keep-flag`, `practice` |
| `vehicles` | `0`–`7`, the original's model number |
| `courses` | `0`–`39`: Leagues A to G with five each, then the Moon |
| `arenas` | `0`–`10` |
| `weapons` | `machinegun`, `homing-missile`, `plasma`, `missile`, `laser`, `swarmer`, `emp-missile`, `quantumtorpedo`, `disruptor`, `mine`, `oil`, `glue`, `emp-mine`, `clustermine`, `ramming` |
| `campaigns`, `pending` | `championship`, `split-screen`, `tour`, `lan` |

**Series.** `first` and `last` are the wins in a row at the beginning and the end, `best` is the longest, and
`broken` says that something was not won in between. This is enough to join two series.

**Money.** The keys of the reference, and `bought` and `sold` as lists of 8 numbers by model.

**Personal best.** `course`, `laps` (0 for a single lap), `mode`, `ticks`, and if known `vehicle` and `date`.
`imported` marks one out of the original's record table. There is one for each course,
number of laps and kind (Time Trial or not).

## Checks

The limit is 8 MiB, with at most 16 levels. A file is used only if every entry is known, every number
in its range, and nothing there twice. One wrong value rejects the whole file.

The game then renames it to `DriverStats.damaged-1.json` (then `-2`, and so on), says so on
standard error, and goes on with what it knows: nothing at the start, everything
counted so far while it runs.

## Finding the driver

`name`, `slot`, `record` and `emblem` describe the profile as it was. The next start compares them
with the profile as it is. The rules are in
[ADR-0008](../docs/decisions/0008-DRIVER-STATISTICS.md#who-a-history-belongs-to).

## Writing

1. Lock `DriverStats.lock`, for at most a moment. If another game holds it, try again next time.
2. Read the file again.
3. If the number of the last attempt is in `commits`, that attempt has arrived. Forget its changes.
4. Add the changes to the histories, by `id`. A driver that another game added is kept as unclaimed.
5. Write everything to a new file, flush it, and rename it over the old one.

Nothing is written when nothing has changed, and no file is created before there is something to count.

## Versions

A file with a higher `version` belongs to a newer game. It is left alone, and the statistics stay closed.
Raise `stats_file_version` for **every** new key or changed meaning, since unknown entries are refused. A newer
game reads version 1 and treats missing numbers as zero.

| Version | New |
| --- | --- |
| 1 | |
| 2 | `rewards` in the money, from the [World Tour](../docs/WORLD-TOUR.md) |

A file is written with the lowest version that can hold it. One without rewards stays version 1, which
the 0.4.0 betas can read. After the first World Tour reward, those betas leave the file alone and
show no statistics.

## The launcher

The launcher copies the file with the profile before another version opens it, and restores both
together. A backup without statistics leaves the present ones alone: the
matching decides which driver they belong to.
