---
title: "Driver Statistics"
summary: "Player guide to the career statistics and personal records of each driver: where they are, what counts, money, records, saves and switching them off."
category: guide
status: current
tags:
  - driver-statistics
  - enhanced
---

# Driver Statistics

The game remembers what each of your drivers has done: races and wins, cars
destroyed and lost, money, cars, weapons, and the best times on every track. It is
part of [Enhanced](ENHANCED.md) and starts counting with your first race.

## Look at them

1. In the launcher, choose **Enhanced**. **Driver Statistics** is on by default.
2. In the main menu, choose **Stats**, then a driver and **Ok**.

Looking changes nothing. The driver, car and track you chose for your next race
stay as they were.

| Page | What it shows |
| --- | --- |
| **Overview** | The career in short, with your favourite car, track and weapon |
| **Racing** | Starts, finishes, places, series of wins, driving and jumps |
| **Combat** | Cars destroyed and lost, how and by whom, and every weapon |
| **Economy** | Where your money came from, where it went, and cars bought and sold |
| **Vehicles** | Every car: what you did with it, and the best laps you hold with it |
| **Tracks** | All 40 tracks, with your personal bests on each |
| **Arenas** | The 11 Fun tracks and the Fun modes |
| **Modes** | Every way to play, and your Championships and World Tour |

On **Tracks**, the left button above the list chooses a league or the Moon. The
right one sorts by track, races, wins, best lap or last race.

The arrow keys, the D-pad of a controller and the mouse all work. Up and down
change the page, right leads into the page, and left leads back out. In a list, up and
down choose a row, and the mouse wheel does too. Escape, or the back button, goes back.

## What counts

Every race and match of a driver counts, alone, in split screen and over the LAN.
In split screen each player's own driver is counted.

- A race counts from the green light. If you leave before you finish, it is **not
  finished**, and it ends a series of wins.
- Starting a race again from the pause menu counts as a new race, except in World Tour.
- **World Tour** races count once you have crossed the finish line, whether or not you
  reached the goal. A race you cancel or restart there never happened, and is not counted at all.
- **Fun practice** counts as driving only.
- In a LAN game each computer counts its own drivers, once the result is final.
  If the game was broken off, the race is *not finished*.
- Spectators, computer drivers and the other players are not counted.

A track is only counted when you drive on it. The lengths are in **u**, the game's own unit, because
nothing in the game says how long it is in metres. A car is about 0.3 u long.

The exact rule for every number is in the [reference](DRIVER-STATISTICS-REFERENCE.md).

## Money

Prize money counts when you can keep it.

- In **Versus** that is after each race.
- In the **World Tour** it is after each race too. What you earned and the rewards of worlds
  and leagues are separate rows.
- In a **Championship**, prizes and purchases wait until you qualify from the league.
  Until then they are shown as **still to be settled**. If you fail, or give up, the league
  takes everything back, and the prizes are shown as **lost with a league**.

So a league you repeat ten times pays once.

## Personal bests

A best time is only compared with equal ones: the same track, the same number
of laps, and either Time Trial or a race with opponents. Each one keeps the car, the mode and
the day.

If you already had records in the old table, the statistics take them over once. They have no car and
no day, because the table does not know them. If two of your drivers have the
same name, nobody gets those records. The old table stays as it is.

## Drivers

Statistics belong to the driver, not to the place in the list. You can change the
name, the emblem and the controls. Deleting a driver in the game deletes the
statistics too.

If you delete a driver in Classic and create one with the same name, the game cannot know
whether it is the same person. The new driver starts at zero, and the old statistics
are kept. **Earlier statistics** on the Overview page adds them, if you want that.

## Saves and switching off

The statistics are in `DriverStats.json` beside the drivers that Enhanced uses. They are written
after a race and in the menus, never while you drive. The launcher
includes the file in its backups. With **Share Classic**, races in Classic
do not count, but the statistics find your drivers again afterwards.

To switch them off, use **Driver Statistics** under **Experience** in the launcher. **Stats**
disappears from the menu, nothing is counted, and what you have is kept.

If the file is damaged, the game keeps it under another name and starts new
statistics.
