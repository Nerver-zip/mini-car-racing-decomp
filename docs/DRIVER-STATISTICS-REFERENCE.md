---
title: "Driver Statistics reference"
summary: "Definition of every statistic: meaning, unit, source in the simulation, modes, how it adds up, exceptions and known limits."
category: specification
status: current
tags:
  - driver-statistics
  - enhanced
  - simulation
---

# Driver Statistics reference

This is the rule for every number of the
[Driver Statistics](DRIVER-STATISTICS.md). The statistics are new behavior of this
project. They read the reconstructed simulation and never change it.

Code: [what one tick means](../src/app/driver_recorder.cpp),
[where a tick is read from](../src/app/race_stats.cpp),
[money and campaigns](../src/app/stats_keeper.cpp),
[how totals join](../include/mcr/app/driver_stats.hpp). File:
[DRIVER-STATISTICS-SAVE.md](../formats/DRIVER-STATISTICS-SAVE.md).

## Common rules

**Source.** Once for every finished simulation tick (1/120 s), after all rules of the tick
have run. In a LAN game only confirmed ticks are read. A guest's forecast runs on copies of
the cars, which nothing here can see.

**Joining.** `sum` adds, `most` keeps the largest and `least` the smallest value.
Sums stop at 2^53 − 1. A race is one value of the same type as the total, so
every total comes from one operation.

**Reset.** Nothing resets a career: not a new Championship, a new World Tour or a
failed league. Deleting the driver in the game deletes it.

**Start and end.** A race or match is *started* when its light turns green while the
driver is in it. It ends for the statistics when the original gives the driver a final
place, or in Time Trial with the last lap. What happens afterwards, while others still drive, counts only
if a shot already on its way destroys somebody.

**Units.** Time is in ticks and shown in seconds. Length is in the world's unit,
*u*, kept in thousandths. **There is no conversion to metres or km/h:** no text, table or
routine of the original gives one. In the original's collision data
([MCR-10-RACE-LIFECYCLE.md](../analysis/evidence/MCR-10-RACE-LIFECYCLE.md)) a car is about 0.3 u long.

**Saving.** Everything here is in the file under the key shown, except quotients such as the average
place, which are computed for the screen. A race is added in memory when it ends and written with the next save, a
moment later. If the game is killed in the middle of a race, that race is missing, and nothing else.

### Which races count

| Case | Rule |
| --- | --- |
| Time Trial, Versus, Championship, split screen, LAN | Count for the drivers of this computer |
| World Tour race driven to the finish | Counts, also when the goal was missed or the window was closed after the finish. Worlds already completed are a mode of their own |
| World Tour race cancelled, restarted, or closed before the finish | Not counted, not even its time |
| Fun practice | Time, distance, speed, jumps and equipment only. No combat, no win |
| Restart from the pause menu (except World Tour) | The first attempt is not finished, the next one is a new race |
| Left before green | Only the time played |
| Left after green, window closed | *Not finished*. Laps, combat and a best lap stay. The series of wins ends |
| LAN race without an agreed result (lost connection, disagreement, left) | *Not finished*. No place, no personal best, and the series of wins goes on |
| LAN driver who gives up or drops out | *Not finished*. The original destroys the car and gives the last places. Neither counts |
| LAN ticks in which the host used a driver's last input again, because nothing arrived in time | Count. The car really drove that way on every computer |
| Coming back into a running LAN race | The game does not offer it |
| Spectators, computer drivers, remote players | Not counted on this computer |
| Replays, and any run with a test or debug variable (`MCR_QA_*`, `MCR_DEBUG_*`, `MCR_LAN_INPUTS`, `MCR_LAN_FAST`, `MCR_LAN_STRICT`) | Not collected. `MCR_QA_DRIVER_STATS=1` turns collection on for tests |
| No profile path, or Classic | Not collected |

### Modes and numbers

| Numbers | Modes |
| --- | --- |
| Time, distance, speed, jumps, reverse, equipment, pickups | All |
| Laps, best laps and race times | All races, not arenas or practice |
| Places, wins, podiums, series, lead, lappings, comeback, clean races, narrowest win | Races with opponents. Wins and series also in matches |
| Destroyed cars, damage, weapons, streaks | All except practice. In Time Trial there is nobody to destroy, but the own car can be lost |
| Score, flags, survival | Matches in arenas |
| Money | Championship, split screen, World Tour, Versus and their LAN forms |
| Championships | Championship, split screen, World Tour, LAN Championship |

## For each mode, car, track and arena

The same table is kept for each of the 12 modes, 8 cars (all paints together), 40 tracks and 11
arenas. The career is the sum over the modes.

| Key | Meaning | Unit | Joins | Source and exceptions |
| --- | --- | --- | --- | --- |
| `started` | Races or matches | count | sum | Green light |
| `finished`, `abandoned` | With and without an end | count | sum | Together they are `started` |
| `placed`, `place_sum` | Races with a final place, and the sum of the places | count | sum | Final place of the original's results. The average is their quotient. Not in Time Trial or practice |
| `best_place` | Best final place | place | least | |
| `wins` | First place | count | sum | At least 2 drivers |
| `podiums` | First three places | count | sum | At least 4 drivers, otherwise nearly everyone has one |
| `laps` | Completed laps | count | sum | The original's own lap counter, so its shortcuts stay legal. The first crossing starts lap 1. Not in arenas |
| `play_ticks` | Time played | ticks | sum | Every tick from the countdown to the driver's end. A pause has no ticks |
| `drive_ticks` | Time at the wheel | ticks | sum | Only after green, with a car that is not destroyed |
| `distance` | Way driven, in the air too | u/1000 | sum | Sum of the distances between ticks. A step over 0.1 u (12 u/s) is a new position, not driving. Neither the tick of a respawn nor the start counts. Pushes by other cars and explosions count, as they move the car |
| `top_speed` | Highest speed on the ground plane | u/1000 s | most | The car's own speed value. Not in the first tick after a respawn, and nothing over 12 u/s |
| `kills` | Opponents destroyed | count | sum | The original's credit table, not the explosion |
| `deaths` | Own cars lost | count | sum | Every time the car goes from driving to destroyed |
| `best_kills` | Most kills in one race | count | most | |
| `best_score` | Best score in a match | points | most | The original's match score |
| `survival` | Longest time without losing the car in an arena | ticks | most | After green, inside one match |
| `captures` | Flags brought home | count | sum | Points of Capture the flag |
| `flag_ticks`, `longest_flag` | Time with the flag, and the longest at once | ticks | sum, most | The driver is the carrier |
| `last_played` | End of the last race | date | most | Clock of the computer |

**Favourites.** Car, track and arena: the most time at the wheel, then the most starts, then the
latest, then the first in the list. Weapon: most cars destroyed, then
damage, then uses, then the first in the list.

## Personal bests

One record for each track, number of laps and kind (Time Trial, or a race with opponents). A
single lap is a kind of its own (`laps` 0). A record holds ticks, car, mode and
date.

- Times are the original's race clock in ticks. It is shown as on the race screen.
- A lap runs from line to line. The first one contains the drive from the grid to the line only
  if the original's clock counts it.
- A best lap also counts in a race that was not finished, a race time does not.
- Of equal times the first one stays.
- **Not compared:** upgrades and weapons, difficulty, the number of opponents and the
  modes with opponents among each other. The mode is shown with the record.

**Imported records.** The original keeps one time per track and a name. When a driver is seen for the first
time and no other driver has that name, a matching entry becomes a personal best for a
Time Trial of one lap, marked `imported`, with no car and no date. Nothing else is
derived from it. A name does not prove who drove, and the table cannot say more.

## Racing

| Key | Meaning | Joins | Rule |
| --- | --- | --- | --- |
| `places` | How often each place, 1 to 8 | sum | Races with opponents |
| `race_wins`, `match_wins` | Wins in a row: now and best | series | A race or match that is not won ends it. Time Trial and practice do not touch it |
| `clean_races` | Finished without losing the car | sum | Races with opponents |
| `lead_ticks` | Time in first place | sum | The original's running order |
| `lappings` | Opponents lapped | sum | The original's lapping event, which also pays |
| `comeback` | Most places gained | most | Worst place when crossing the line, less the final place |
| `longest_race` | Longest finished race | most | Race clock |
| `narrowest_win` | Least armor left at a win | least | Percent of full armor when crossing the line, at least 1 |
| `false_starts` | False starts | sum | The original's flag |

## Combat

| Key | Meaning | Joins | Rule |
| --- | --- | --- | --- |
| `human_kills`, `computer_kills` | Destroyed cars by who drove them | sum | Together they are the kills |
| `deaths_by_human`, `deaths_by_computer` | Lost to another driver | sum | The original credits that driver |
| `deaths_by_false_start` | Lost to the punishment for a false start | sum | Within 2 ticks of it |
| `deaths_by_self` | Lost to one's own weapon | sum | Nobody else is credited, and an own shot or mine hit in that tick |
| `deaths_by_course` | Everything else | sum | Falls, water, lava, walls. Every loss is in exactly one of these five |
| `damage_dealt` | Damage to others | sum | Nominal damage of each accepted hit, also when less armor was left. Not what a shield took |
| `damage_taken` | Armor lost | sum | Real decrease between two ticks. The punishment for a false start counts |
| `multikills`, `best_multikill` | Kills in quick succession | sum, most | Each less than 180 ticks (1.5 s) after the one before. A chain counts once, its length is the record |
| `best_streak` | Most kills without losing the car | most | Inside one race |
| `best_race_kills`, `best_match_kills` | Most kills in one race or match | most | |
| `first_strikes` | First kill of a race by anyone | sum | Several in the same tick all count |
| `revenges` | Destroyed the one who destroyed you last | sum | Once for each loss, inside one race |
| `shields` | Shields used up by hits | sum | Not one that was lost with the car |

The limit of 180 ticks is the time in which the original itself joins two attacks to a combined
bonus.

**Weapons.** `uses`, `hits`, `kills` and `damage` for the nine front weapons, five rear weapons and
ramming.

- A use is a shot or a drop, as the simulation reports it. A salvo of several missiles can
  be one use and several hits, so hits can be more than uses.
- A hit that a shield takes is a hit without damage.
- The kill belongs to the weapon of the driver's last accepted hit on that car in the same tick,
  in the order in which the tick applies them. If there is none, no weapon gets it. The
  weapons can therefore have fewer kills than the driver.
- Oil and glue do no damage. A car that drives in counts once until it is out again.
- Fragments of a clustermine belong to the clustermine.
- Ramming has no uses. Touching a car is a hit only if it does damage, at least 1 point.

## Money

All amounts are the original's transactions, in its credits. Nothing is derived from changes of the balance, except in the garage, where the
change is the price.

| Key | Meaning |
| --- | --- |
| `places`, `kills`, `pickups`, `lappings` | The four parts of the prize money, as in the results table. In a World Tour replay, the share that was paid |
| `rewards` | World Tour: rewards of worlds and bonuses of leagues |
| `sold_vehicles` | What the dealer gave for the old car, with everything in it |
| `sold_equipment` | Refunds in the garage |
| `vehicles` | Price of cars, without the trade-in |
| `upgrades` | Motor, armor and tires |
| `equipment` | Weapons, special items and their upgrades |
| `bought`, `sold` | Cars, by model |
| `highest_balance` | Most money in hand (`most`) |
| `best_reward` | Best prize of one race (`most`) |

**Earned** is the four prizes and the rewards. **Money in** adds the sales. The starting money is not
earned.

**Provisional money.** Money of a campaign goes to `pending`. It is moved to
`settled` when the driver qualifies from the league or wins the Moon, and to `lost`
when the league is failed. A new campaign and leaving one that is only in memory also
mean `lost`. The pages show `settled`.

| Mode | Its money |
| --- | --- |
| Time Trial, practice, Fun matches | None. The money in the menus of Fun is a setting |
| Versus, LAN Versus | Settled after each race |
| Championship, split screen, LAN Championship | Pending. Lost when the player goes back to the main menu, because the original saves only at the start of a league |
| World Tour | Settled after each race and each purchase, since nothing takes it back. A missed goal pays nothing |

A race that is cancelled pays by the present order in the original. That money counts, although the race is *not finished*.

## Championships

`started`, `qualified` (leagues passed), `failed` (leagues) and `won` for the Championship, split screen,
the World Tour and the LAN Championship. In the World Tour, `qualified` counts completed leagues,
`failed` stays 0 and `won` means that every world is complete. Also `best_league` (highest league in which a race was settled),
`moon_races` (started on the Moon in any mode) and `moon_titles` (campaigns won there).
A Championship that is loaded is not started again.

## Curiosities

| Key | Meaning | Joins | Rule |
| --- | --- | --- | --- |
| `jumps`, `air_ticks` | Jumps, and time without the road | sum | A jump is at least 24 ticks (0.2 s) without contact. The drop onto the grid and after a respawn is not one |
| `longest_jump`, `longest_jump_ticks` | Longest jump by length and by time | most | Length on the ground plane, from the last contact. The two can be different jumps. A jump that ends with the car destroyed does not count |
| `reverse_distance`, `reverse_speed` | Backwards | sum, most | On the ground, faster than 0.02 u/s |
| `nitros`, `jumpjets` | Activations | sum | |
| `repairs`, `ammunition`, `money_pickups` | Collected on the road | sum | |
| `longest_session` | Most time played without closing the game | most | Sum of the play time since the start of the program |

## Left out

| Idea | Reason |
| --- | --- |
| Speed in km/h, distance in km | No conversion exists in the original |
| Overtaking | The running order flickers when two cars are side by side. A limit for it would be invented |
| Accuracy in percent | Salvos hit several times for one use |
| Flags returned | The match reports no driver for it |
| Current balance | Belongs to a campaign, and its screens show it |
| Best times for each car and mode on a track | The file would hold them, but most would stay empty. The record names its car and mode |
