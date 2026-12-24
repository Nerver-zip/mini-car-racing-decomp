---
title: "ADR-0008: Driver statistics read the simulation and have a file of their own"
summary: "Why statistics are read from finished ticks, how a history finds its driver without an id in the original profile, how provisional money and LAN results are kept out, and how the file stays safe."
category: decision
status: current
tags:
  - driver-statistics
  - architecture
  - enhanced
---

# ADR-0008: Driver statistics read the simulation and have a file of their own

Statistics are **new behavior**, not a reconstruction. The
[player guide](../DRIVER-STATISTICS.md) describes them from the outside, the
[reference](../DRIVER-STATISTICS-REFERENCE.md) defines each number, and the
[report](../MCRE-04-REPORT.md) says what was checked.

## One place that reads, nothing that writes

`DriveLoop::step_once` calls the statistics once, after all rules of a tick.
[`RaceStats`](../../include/mcr/app/race_stats.hpp) takes the race as `const`, compares it
with the tick before, and keeps running totals for the drivers of this computer. There are
no counters in the simulation, so it cannot depend on them.

Alternatives:

- **Counters at each event** would be spread over a dozen files of reconstructed code. Each would be a
  place where a difference from the original could slip in.
- **A list of events** would make the simulation produce data that only this feature needs.
- **Reading the results screen** is too late for distance, weapons and laps.

One field was added to the simulation: the report about a mine's contact now says which kind of
mine it was. The report is created anew each tick, and no rule reads it.

## One type for a race and a career

A race produces a `DriverStats`, the same type as the lifetime total. All joining is one `merge`.
It is associative, also for series of wins and for provisional money. So it does not matter whether races are
joined in memory, while a write is waiting, or in the file.

## Who a history belongs to

The original profile has no driver id. It has eight places, names that are not unique, and it moves
everyone up when a driver is deleted. The profile must keep the original format,
so an id cannot be added to it.

Each history has a random id in our file, next to what the profile looked like when it was last
written: name, place, a checksum of the whole driver record, and whether an emblem was ever chosen.
While the game runs, histories move with their drivers. On the next start, they are matched in
this order:

1. **The same name and the same record.** Nothing has changed. This also finds a driver who moved up.
2. **The list of names is unchanged.** The driver in the same place is the same one, with other
   keys, paint or records. Exception: an emblem never goes away in the original, so a driver
   without one, where one was known, is a new driver.
3. **The only driver with that name,** in the same place or moved up, with the same exception.
4. Otherwise the driver is new. The old history stays in the file as *unclaimed*.

If two candidates are equal, none is chosen. A wrong assignment would mix two careers for good, while
an unclaimed history can be added later: the Overview page offers **Earlier statistics**
for a history with the same name, and the player decides.

One case cannot be recognised: Classic deletes a driver and creates another with the same name in the same place, who
chooses an emblem before Enhanced starts again. Nothing in the profile tells the two apart.

Deleting a driver in the game deletes the history, as the original does with everything else.

## Money that may be taken back

A failed league gives back its money, and the Tour lets the player try again. Counting prizes at
once would reward failing. So a campaign's money waits as *pending* and is
settled or lost with the league, as a whole. A race that ends a league carries
both its prize and the decision in one delta, which is applied once.

The Championship lives in memory between leagues, so its pending money is lost when the
player returns to the main menu. A Tour is saved after each race, and its pending
money is saved too.

If the game is killed in the middle of a league, the Championship's pending money stays in the file until the
next visit to the main menu, and is lost then.

## Local network games

- Only **confirmed** ticks are counted. The forecast of a guest drives copies of the cars and never
  calls the statistics.
- A result only counts after the session has reached its results. Otherwise the race is not finished.
- Each computer writes about its own drivers. Nothing is sent, so the protocol and its version stay as they are.
- A computer without the feature plays with others as before.

## A file of its own

`DriverStats.json` lies [beside the profile](../../formats/DRIVER-STATISTICS-SAVE.md), like the Tours. Reasons: the
original must be able to read the profile, an older game must not lose what it does not know, and the launcher
already handles files that belong to a profile.

- **When.** Together with the profile: after a race, in the menus and at the end of the program. Never
  while a race runs.
- **How.** The whole file, staged and renamed. A lock keeps two games apart. Before each write the file is
  read again and only the changes are added to it, so that a second game on the same profile loses nothing.
- **Once.** Each write has a random number, and the file keeps the last 32. If a write
  fails after it has reached the disk, the next one sees its number and does not add it again.
- **Damaged** files are kept under another name. **Newer** files are left alone and the feature stays closed.
- **A failed write** is reported on standard error. The numbers stay in memory for the next try, and the game goes on.

A database was considered. The file has less than 90 KB for a driver who has done everything, is never written
during a race, and can be read with any text editor. SQLite would be a new dependency
for the same result.

## Screens from the original's parts

The original has no such screens. They are built from its window, buttons, tabs,
list, plates, fonts, course maps, turning car and weapon icons, and placed on the 640x480
picture like all others. So they follow the graphics options without code of their own, and
need no new art and no asset package.

**Stats** is a button in the main menu, because it belongs to all modes. Looking at a driver does not
choose them for the next race: the pages have a state of their own.

## No kilometres

Nothing in the original says how long its unit is. Kilometres would look familiar
and be invented. The screens show the unit itself, and one line says how long a car is.

## Consequences

- A new number needs a field, a line in its table and a rule in the recorder. File, joining and
  tests follow from the table.
- An older game ignores the file. It does not know the drivers' changes, which the matching above handles.
- A new field raises the version of the file: an older game would drop what it does not know, so it must not write.
- Classic is untouched. It neither opens the file nor shows the button.
