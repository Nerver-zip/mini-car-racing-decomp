---
title: "MCRE-04 Driver Statistics: validation"
summary: "What the Driver Statistics count, how the numbers, saves, screens, LAN games and performance were checked, how Classic compares with the state before, and what was not checked."
category: tracking
status: current
tags:
  - driver-statistics
  - enhanced
  - report
---

# MCRE-04 Driver Statistics: validation

Every driver has a career now: eight pages under **Stats** in the main menu, from races
and wins to weapons, cars, tracks, arenas and money. The
[player guide](DRIVER-STATISTICS.md) explains them, the
[reference](DRIVER-STATISTICS-REFERENCE.md) defines each number, the
[decision record](decisions/0008-DRIVER-STATISTICS.md) says why it is built this way, and the
[format](../formats/DRIVER-STATISTICS-SAVE.md) describes the file.

**The statistics are new behavior, not a reconstruction.** They read the simulation and
never change it. Nothing here is a claim about the original game, except where a
comparison with the original is named.

## Result

| Question | Answer | Evidence |
| --- | --- | --- |
| Does the simulation change? | No. The complete state oracle agrees with the original in all 157 cases, and simulated races with and without statistics are equal tick by tick. | [Simulation](#the-simulation-is-the-same) |
| Are the numbers right? | They agree with the simulation's own result, credit and money tables, in automated races of every kind and in self-driven Tours. | [Numbers](#the-numbers) |
| Are saves safe? | Killed games, failed and repeated writes, two games at once, damaged and newer files are covered. The original profile is not touched. | [Saves](#saves) |
| Does it slow the game down? | No. 1 to 2.4 µs in a tick of 8,333 µs, less than 0.03 %. Frame times and memory do not differ measurably. | [Performance](#performance) |
| Do LAN games work? | Yes. Two computers agree on the results, each counts only its own drivers, and a broken game gives no false result. | [LAN](#local-network-games) |
| Is Classic unchanged? | Yes. All menu and race scenarios give the same states, sounds and saves as before. | [Classic](#classic) |

## What is counted

| Area | Career | Mode | Car | Track | Arena | Page |
| --- | --- | --- | --- | --- | --- | --- |
| Started, finished, not finished | yes | yes | yes | yes | yes | Overview, Racing, Modes |
| Places, wins, podiums, average and best place | yes | yes | yes | yes | yes | Racing, Vehicles, Tracks, Arenas |
| Time, time at the wheel, distance, top speed | yes | yes | yes | yes | yes | Overview, Racing, Modes |
| Laps | yes | yes | yes | yes | no laps there | Racing, Tracks |
| Best lap and race time | by track | shown with the record | best laps of a car | yes | no | Tracks, Vehicles |
| Cars destroyed and lost | yes | yes | yes | yes | yes | Combat |
| By whom, damage, streaks, multiple strokes, revenges | yes | no | no | no | no | Combat |
| Uses, hits, destroyed cars and damage of 14 weapons and ramming | yes | no | no | no | no | Combat |
| Score, flags, survival | yes | yes | yes | no | yes | Arenas |
| Money in and out by kind, cars bought and sold | yes | no | bought and sold | no | no | Economy |
| Championships, leagues, titles, the Moon | by kind | yes | no | no | no | Modes |
| Series, lead, comeback, lappings, narrowest win | yes | no | no | no | no | Racing |
| Jumps, reverse, nitro, pickups, longest session | yes | no | no | no | no | Racing, line of curiosities |

The [reference](DRIVER-STATISTICS-REFERENCE.md) has the rule, unit and exceptions
of each, and a list of what was left out and why. Kilometres are the most visible gap:
nothing in the original says how long its unit is.

## The simulation is the same

- **State oracle.** The full certification run of the [QA harness](QA-HARNESS.md#run-a-comparison-suite) compared
  this simulation with recordings of the original: 157 of 157 cases passed, none
  skipped, `certified=true`.
- **With and without.** [stats_race_test.cpp](../tests/stats/stats_race_test.cpp) runs
  races and all three kinds of matches twice from one seed. The complete state and the random stream are equal
  after every tick.
- **In the game.** Four whole Tour races were driven by the same self-driven car with the
  feature on and off. Tour save, results, money, standings, random state and driver file were equal after every
  race.
- **One changed line.** The report about a mine's contact says which kind of mine it was. No rule
  reads it.

## The numbers

**Automated,** without game data, in the normal test suite:

| Test | What it covers |
| --- | --- |
| [stats_model_test.cpp](../tests/stats/stats_model_test.cpp) | Joining, limits, series, personal bests, favourites. Joining in any grouping gives the same total |
| [stats_recorder_test.cpp](../tests/stats/stats_recorder_test.cpp) | One rule at a time: finish, giving up, restart, falls, own weapons, false starts, respawns, jumps, flags, practice |
| [stats_race_test.cpp](../tests/stats/stats_race_test.cpp) | Whole simulated races with everyone armed. Kills, deaths, laps, places, score and prizes equal the simulation's own tables |
| [stats_keeper_test.cpp](../tests/stats/stats_keeper_test.cpp) | Campaign money that is passed, failed, cancelled or left. A whole Tour. Garage. Creating, renaming and deleting drivers |
| [stats_store_test.cpp](../tests/stats/stats_store_test.cpp) | The file, see [Saves](#saves) |
| [stats_screens_test.cpp](../tests/stats/stats_screens_test.cpp) | Texts at their limits, lists, sorting, and every control by keyboard |

**In the game,** a self-driven private build played Tours through the real menus. After each
race, a script compared the statistics with the Tour's own save:

- Places, number of races and money earned less money spent agree with the campaign's balance.
- A league that is passed settles its money, a league that is failed gives it back.
- Unranked races are counted in a mode of their own and pay nothing.
- After closing and starting the game, every number and page is the same.

The longest run was 40 Tour races and 8 unranked ones in one session, in Leagues B and C. It passed one league and failed
three times. Each of the 48 races agreed with the Tour's save.

Playing found errors that the first tests did not have:

| Seen | Changed |
| --- | --- |
| 148 "ramming hits" with 1 point of damage in one race: touching a car counted | A contact is a hit only if it does damage |
| Giving up a LAN game counted as a lost car and a last place | Neither counts. The race is *not finished* |
| Survival time grew in practice, where nobody attacks | It needs opponents |
| Arenas opened on the first arena, Tracks on the favourite | Both open on the favourite |
| "Used" looked like "Lsed": the original's small font draws its capital U without the right side | Small texts avoid this letter, as they already avoid its comma |

## Saves

- **Survive everything.** A game killed in the middle of a race loses that race only.
- **Once.** A write whose answer was lost is not added a second time.
- **Two games** on one profile add to the same file and lose nothing.
- **Damaged** files are set aside under another name. **Newer** ones are left alone, and the pages say so.
- **Drivers** keep their history when renamed, moved up, changed in Classic or copied with a
  backup. If it is not clear whose a history is, none is chosen. The player can add it on the
  Overview page.
- The launcher's backups contain the file and restore it.
- The original `AsphaltDuell.ini` is byte for byte the same with the feature on and off, after four Tour
  races.

## Local network games

Two games on one computer over loopback, each with its own private display, controlled by the
[LAN harness](QA-HARNESS.md) with `--statistics`:

| Case | Result |
| --- | --- |
| Versus, then a second race that both give up | Second and first place, each only on its own computer. The second race is *not finished* on both, without a lost car |
| Two drivers on one computer against one | Each of the three has a history of their own with the same 832 ticks |
| Championship, ten races given up, league lost | 10 races not finished with exactly 7,600 ticks on both. League failed once. Prize money and cars bought are in `lost` |
| Capture the flag to the end, then a match given up | Equal time on both. The flag and the win belong to the right driver |
| Keep the flag against the clock | Equal time on both |
| Host with delays and freezes up to 3 s, then the guest | Both games end with one agreed result, counted once |
| One game killed in the race | The other counts one race not finished. The killed one wrote nothing |
| Time Trial after leaving the LAN game | Counted in its own mode |

All of them passed. Versus, both flag matches and one run with normal delays used the full Enhanced picture. The others
drew the plain one, because Enhanced split screen on software graphics is too slow for the harness's time limits.

Not run: two real computers with statistics, and Wine. The statistics send nothing, and the protocol
has the same version.

## Performance

Intel i5-1135G7 (4 cores, 8 threads), Iris Xe, 15 GB, on AC power with the governor `powersave`, Linux,
release build. Each race ran for 15 seconds at normal speed, three times with the statistics and three times
without, alternating. Drawn on the graphics card without a window at 854x480, without vertical
sync. The numbers are the medians of the three runs, from `MCR_QA_FRAME_TIMES=1`. A tick has 8.33 ms.

| | Tick without, mean | Tick with, mean | Statistics, mean | 99th percentile | Share of the tick |
| --- | --- | --- | --- | --- | --- |
| Time Trial | 0.0254 ms | 0.0282 ms | 1.5 µs | 2.7 µs | 5.3 % |
| Match in an arena, one computer driver | 0.0627 ms | 0.0675 ms | 1.1 µs | 1.9 µs | 1.6 % |
| Championship, full grid of 8 | 0.5236 ms | 0.5220 ms | 2.0 µs | 4.0 µs | 0.4 % |
| Split screen, 2 players | 0.6211 ms | 0.6152 ms | 2.4 µs | 5.7 µs | 0.4 % |
| Split screen, 4 players | 0.6056 ms | 0.6072 ms | 2.3 µs | 6.4 µs | 0.4 % |
| LAN match, two games on one computer | not measured | 0.35 ms | 1.5 µs | 5.9 µs | 0.4 % |

| Whole frame, ms | Median without / with | Mean | 99th percentile | Highest memory |
| --- | --- | --- | --- | --- |
| Time Trial | 1.41 / 1.47 | 2.57 / 2.70 | 14.1 / 14.5 | 316 / 314 MB |
| Match in an arena | 1.47 / 1.47 | 2.63 / 2.61 | 14.0 / 14.0 | 304 / 306 MB |
| Full grid of 8 | 6.25 / 6.25 | 7.64 / 7.62 | 17.9 / 17.0 | 318 / 319 MB |
| Split screen, 2 players | 14.45 / 14.31 | 13.74 / 13.56 | 19.0 / 19.1 | 318 / 318 MB |
| Split screen, 4 players | 16.86 / 16.86 | 19.16 / 19.07 | 31.1 / 30.8 | 318 / 317 MB |

- **Simulation.** The goal was less than 1 % more simulation time. Every race with a full grid meets it. A Time Trial
  and a small match do not, because their whole tick takes only 0.03 to 0.07 ms: 1.5 µs are 5 % of that, and 0.02 % of
  real time.
- **Frames.** The differences are at most 0.15 ms in median and mean, and go both ways. The longest frame, about
  0.77 s in every run, is the first one, which loads the scene.
- **Memory.** No difference can be measured. A career has 15 KB, and one race the same for each driver.
- **Allocations.** None in any tick. The test counts every allocation of the program while the races run.
- **Long session.** The same 48 races were driven in one session of 21 minutes with and without statistics, at 16 times the
  speed. Results and money were the same in all of them. Memory rose from 335 to 435 MB with and to 483 MB
  without them.

**Saving** happens in the menus and after races, never during one:

| File | Size | Save, median | 95th percentile | Open |
| --- | --- | --- | --- | --- |
| One new driver | 2 KB | 12 ms | 15 ms | 0.1 ms |
| One driver with everything, 640 personal bests | 86 KB | 16 ms | 81 ms | 2.5 ms |
| Eight new drivers | 5 KB | 25 ms | 41 ms | 0.2 ms |
| Eight drivers with everything | 682 KB | 65 ms | 74 ms | 27 ms |

100 saves each on the internal SSD (ext4), including waiting for the disk. The slowest took 177 ms. The file does not
grow with the number of races, only with what a driver has seen for the first time. After the 48 races of the long
session it had 7 KB.

## Screens

Looked at in 640x480, 1280x960 and 1280x720 widescreen with enhanced artwork, for a driver
with 412 races, one without any, and one with the widest possible name. Everything is built from the original's own
parts, so there is no new artwork. Mouse, keyboard and controller
use the same controls. The tests reach every control by keyboard.

## Classic

The state of the branch before this work (the Championship Tour, `9064c11`) and this branch ran the same scenarios in
**Classic at 640x480**, with every Enhanced feature off. Pictures, screen states, sounds and saved
profiles were compared.

- **83 menu scenarios.** 78 are equal, with 1,645 pictures. Six of these stop early in both builds at the same
  step, waiting for a notice that the game no longer shows. One records a live animation by the clock: its pictures
  differ, everything else is equal. The other four need a profile that an earlier scenario leaves behind and did not
  start in either build, so they say nothing.
- **18 race scenarios.** States, sounds and saves are equal in all. Every picture is equal in four of
  them. In the other 14, only pictures of the running race differ, because the clock decides their moment. The old build
  compared with itself differs in the same 14.
- With the feature off, the button is missing and no file is created (tested). Classic always has it off.

The full Classic simulation is covered by the [state oracle](#the-simulation-is-the-same).

## Test runs

Both suites ran on the final state, with the local game data present:

| Suite | Passed | Skipped |
| --- | --- | --- |
| `dev` | 329 of 336 | 7 |
| `core` | 314 of 321 | 7 |
| State oracle, certification | 157 of 157 | 0 |

Six of the skipped tests need an emulator that the system Python does not have. The same comparisons ran in the
certification, which uses the environment that has it. The seventh needs a capture that is not on this computer.

## Not checked

- **Playing on Windows.** The build and its tests pass there, natively in CI, but nobody opened the pages or drove a race.
- **A real controller.** The menus treat it like the keyboard, and the statistics add nothing of their own.
- **Two real computers in a LAN,** see above.
- **A person playing for weeks.** Long careers are prepared or self-driven.
- One case in which a history goes to the wrong driver
  [cannot be recognised](decisions/0008-DRIVER-STATISTICS.md#who-a-history-belongs-to).

## Ideas for later

- Goals and medals from the numbers that exist.
- The best time for each car and mode on a track. The file has room for it, the page has not.
- Comparing two drivers side by side.
- Showing a new personal best on the results screen.
