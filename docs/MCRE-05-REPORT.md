---
title: "MCRE-05 World Tour: validation"
summary: "World Tour as a campaign of its own: what was found in the Championship Tour, the separation from the Championship, whole campaigns in the real game, saves and migration, input and display, the Championship regression, performance, and what was not checked."
category: tracking
status: current
tags:
  - world-tour
  - enhanced
  - report
---

# MCRE-05 World Tour: validation

The Championship Tour of the 0.4.0 betas is now the World Tour: eight leagues of five
worlds, each with a goal of its own, permanent progress and its own money. The
[player guide](WORLD-TOUR.md) explains it, the
[decision record](decisions/0009-WORLD-TOUR.md) says why it is built this way, the
[format](../formats/WORLD-TOUR-SAVE.md) describes its save, and the
[evidence note](../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md) says where its numbers come from.

**World Tour is new behavior, not a reconstruction.** Nothing here is a claim about the
original game, except where a comparison with it is named.

## Result

| Question | Answer | Evidence |
| --- | --- | --- |
| Is it independent of the Championship? | Yes. It has its own campaign, rules, screens and save. The Championship session has no Tour code any more. | [Separation](#separation) |
| Can the whole campaign be played? | Yes. A computer driver in the player's car completed all 40 worlds in the real game, through its menus. | [Whole campaigns](#whole-campaigns-in-the-real-game) |
| Can a player get stuck without money? | No way was found. Three of four kinds of driver complete it on Easy and Medium, the weakest does not. | [Economy](#economy) |
| Is anything paid twice? | No. Late, repeated, foreign and reopened results change nothing. | [Awkward moments](#awkward-moments) |
| Are old Tours kept? | Yes. They are taken over without paying anything, and the old file is not changed. | [Saves](#saves) |
| Can a league be added? | Yes. A test league needed only its definition, and opened for a finished campaign. | [A ninth league](#a-ninth-league) |
| Is the original Championship unchanged? | In every scenario compared: the same states, sounds and saves as before. | [Championship](#the-original-championship) |
| Is the simulation unchanged? | Yes. No file of the simulation or of LAN games changed, and the complete state oracle agrees with the original in all 157 cases. | [Simulation](#simulation) |

## What was there before

The Championship Tour was a Championship with a map. `ChampionshipSession` held both and
asked at many steps which one it was. These rules came from the Championship and stood in the way:

| Found in the Championship Tour | World Tour |
| --- | --- |
| Ten races for each league in a fixed order, two rounds of the same five stages | Five worlds, each completed once |
| Points and a rating. Only the best 3 went on | A goal for each world, shown before the race |
| A lost league took back money, car and equipment, and started again | Nothing is ever taken back |
| Races that were driven again paid nothing | A quarter of the money |
| Cancelling a ranked race gave last place | Cancelling leaves no trace |
| Rivals who earned and bought during the campaign | Opponents who belong to the world |
| The Championship's results, rating, GAME OVER and ending screens | Its own result and completion screens |
| A save with the state of a whole Championship | Completed worlds, money, car and records |

The map, the nine pictures, their package, the garage and the race itself are kept.

## Separation

- The race takes a `CircuitRace` and reports a `RaceOutcome`. Neither says which campaign it is for.
- `world_tour::Campaign`, its content, rules and save know nothing of the menus, SDL or the
  Championship, and are tested without them.
- `ChampionshipSession`, its results and the LAN session contain no mention of a Tour.
- World Tour keeps the switch of its predecessor. Switched off, or in Classic, the two rows
  are missing from the menu and its save is not opened. Both were tried in the real game.

## Automated tests

| Test | Covers |
| --- | --- |
| `world-tour-rules` | The shipped content, bad content, goals, a whole campaign with failures and replays, a league and a world added later, records, refused changes, opponents, the lap clock |
| `world-tour-save` | Round trips, 0 to 40 worlds, impossible and damaged files, newer versions, three old Tours, times from the statistics, failed writes |
| `world-tour-flow` | The menus and `RaceSession` as in the game: races, cancel, results that arrive twice or late, missed goals, the whole campaign, a Championship beside it, several drivers |
| `world-tour-screens` | Every sign and button at each of the 41 stages, keyboard focus, texts, missing and damaged pictures |
| `stats-*` | World Tour races, rewards and playing time in the Driver Statistics, files of both versions |
| `launcher-lifecycle` | Backup and restore of `WorldTour.json` |
| `championship-*` | The original campaign. Unchanged |

## Whole campaigns in the real game

A self-driving build let one of the original's 64 computer drivers take the player's wheel.
A script used the menus with the pointer, bought upgrades in the garage and compared the
displayed result, the save and the statistics after each race. The race ran at up to 32 times
its speed, with the same ticks.

| Driver | Difficulty | Races | Outcome |
| --- | --- | --- | --- |
| 13, strong, with all opponents armed | Medium | 63 | All 40 worlds, 16 missed goals, 7 replays for money. Nine of the missed goals were in League F, World 5 |
| 13, strong, before League A had weapons | Medium | 44 | All 40 worlds, 4 missed goals |
| 13, strong, an earlier build with the same numbers | Medium | 83 | All 40 worlds, 7 replays for money, 36 missed goals. The script kept trying some worlds with the same car |
| 37, average, before League A had weapons | Medium | 24 | Stopped as planned in League E, with 23 worlds and 1 missed goal |

- Every reward was what the [table](../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md#the-numbers) says,
  each league bonus came once, and a replay paid a quarter.
- Money in the campaign, in the file and in the statistics agreed after each race.
- The game was closed and opened again every seven races. Nothing was lost.
- The last worlds of League G and of the Moon, which ask for a win, were won.

## Economy

The [simulation of 24 campaigns](../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md#results) (2,638 races)
led to these results:

- The average and the strong driver complete the World Tour on Easy and Medium in 41 to 108 races,
  mostly 55 to 85. That is one and a half to three hours of racing.
- A replay earns an upgrade in three to seven races. A first completion pays four to five times as much.
- **There is always a way to earn.** The first world only asks to finish, a completed world stays
  open, and a missed goal costs nothing.
- The weakest of the four drivers completes all worlds on Easy, 34 and 35 on Medium and 18 on Hard within 160 races.
  It leaves the road where money does not help.

## What playing it showed

The owner tried the World Tour on their own computer and reported two things that no test had shown.

**The opponents did not shoot.** In World 1 none of the seven had a weapon, and one in World 2, because the budgets
of League A began at the price of a car. Now no opponent has less than the Championship gives, and all 280 are armed. On Hard,
those of League A fire 65 to 121 shots a race, and in the Championship it is 95 to 103 on the same courses. The
[evidence note](../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md#opponents-that-shoot) has the comparison. The
owner confirmed that it feels right.

**The race appeared late after Start.** Time stamps showed the same steps with the same cost as in the Championship. The time
went into reading the enhanced pictures of the course, 30 MB and more, from a hard disk. Every world is a course that has
not been driven lately. The menus now read these files while the player is still choosing. Time from the click to the first
picture on that computer, on a hidden screen, with the files dropped from memory before each visit to the menu
and about two seconds spent there:

| Race | Before | Now |
| --- | --- | --- |
| World 2 | 1.2, 1.3 and 1.7 s | 0.7, 0.7 and 0.7 s |
| Championship, first race | 1.4 s | 0.6 and 0.6 s |

Who presses Start at once still waits for what has not been read yet. Without enhanced pictures nothing is read ahead.

## Awkward moments

Tried in the real game, with the files compared byte for byte before and after:

| Moment | Result |
| --- | --- |
| **Cancel race** | Save and statistics unchanged |
| **Start again**, then cancel | Unchanged |
| **Start again**, then finish | One race, with the time of the second start |
| Game killed during a race | Unchanged, same world next |
| Window closed during a race | Unchanged |
| Window closed 1.0 to 1.5 seconds before the results appear, after the finish | The race counts and pays once |
| Window closed 3 seconds before the results appear, before the finish | Unchanged |
| Game opened again after a result | Pays nothing again |

## Saves

- An old Tour of two drivers was opened in the real game. Money, car, equipment, difficulty and
  completed leagues were taken over, nothing was paid, and the old file stayed as it was.
- The same old file always gives the same campaign. Tests cover a Tour at its start, one in League C
  and a won one.
- A finished campaign takes about 10 KB.
- The 0.4.0-beta.4 state of `main` opened a folder that the World Tour had written. The old Tour was there as it had
  been left, and no file changed.

## A ninth league

A build with `-DMCR_WORLD_TOUR_TEST_LEAGUE=ON` opened the save of the finished campaign.
League H with three worlds was open at once, the map said 40 of 43 worlds, and its worlds with two and three
laps and three kinds of goals were completed. Its bonus was paid once. The normal build then opened
the same save, showed 40 of 40 and kept the three unknown worlds in the file. The option is off by
default, and refused in a build with the release keys.

## Input and display

| Checked in the real game | Result |
| --- | --- |
| Pointer | Every campaign above |
| Keyboard alone | From the main menu to a new World Tour, a race, cancel, the result and back to the map. It showed that Down from a sign led to the nearest button instead of **Start**; this is corrected and tested |
| Virtual controller alone | The same way, with a purchase in the garage and the pause box |
| 640x480, original pictures | All screens |
| 1280x960 and 1920x1080 with HD pictures | Map, league, result, both completion screens |

## The original Championship

Every menu scenario of the [QA harness](QA-HARNESS.md) was played in Classic at 640x480 with
`main` and with this branch, and compared.

| Scenarios | Equal to `main` | Different |
| --- | --- | --- |
| 73 menu scenarios | States, sounds and saves of all, and all 1,502 pictures of 72 | One garage animation that follows the clock |
| 6 older menu scenarios | Everything up to their last step (143 pictures) | None. They expect a notice in place of a race that starts by now, so they stop there in both versions |
| 18 scenarios with races | States, sounds and saves of all | 99 of 525 pictures, taken while the clock runs |

Played twice with `main` alone, the same garage animation differs, and so do 101 of the 525 race pictures. These
differences are therefore not from this branch. Four more scenarios build on the profile that another one
saved. They were run in their order with this branch only, and passed.

The scenarios cover the setup screens, car selector, garage with buying and selling, withdrawal, results, rating,
saving and loading. Promotion, a lost league, prize money and the ending are covered by the unchanged Championship tests.
In Enhanced, a Championship was also played with the virtual controller: a purchase, a race,
withdrawal, results, rating and Quit, and a league that was not qualified.

No Championship test was changed. The former Tour had test files of its own, which the World Tour's replace.

## Other modes

| Mode | Checked in the real game |
| --- | --- |
| Time Trial | Scenarios above, and with the virtual controller |
| Versus, Fun | Scenarios above, and with the virtual controller |
| Split screen | Four virtual controllers, and mixed with the keyboard |
| LAN | Two games on one computer: Versus, Fun, a Championship race, and a Championship league that was lost |
| Driver Statistics | World Tour and LAN races were counted as before |

The controller checks of the QA harness no longer worked since the menus had got their
**Stats** and Tour buttons. They take the right way again.

## Simulation

The complete certification run of the [QA harness](QA-HARNESS.md#run-a-comparison-suite) compared the game with the
recordings of the original on the source of commit `f2f838f`: 157 of 157 cases passed, 0 diverged, 0 invalid, `certified=true`
(schema `mcr.oracle-suite.v1`, profile `certification`, strict repeats included). It covers the shared simulation in Championship,
Versus, Fun and Time Trial scenes. World Tour itself has no counterpart in the original.

## Performance

A Championship race with eight cars ran for 18 seconds, three times with `main` and three times with this
branch, alternating (640x480, drawn by the processor, `MCR_QA_FRAME_TIMES=1`):

| Mean of the three runs | `main` | This branch |
| --- | --- | --- |
| Simulation tick | 0.72 ms | 0.71 ms |
| Drawing a frame | 26.9 ms | 26.9 ms |

World Tour adds one thing to a race: a clock that compares the player's lap number after each tick. It takes about
1 ns of a tick of 8.33 ms. Saving happens in the menus, never during a race.

## Not checked

- **No person has played the campaign to its end.** The owner has tried races of League A, and their save holds no
  finished one. How hard the later leagues feel is unknown. Computer drivers do not learn a
  course and hardly vary.
- No real controller, and no Windows computer. The Windows build passed its 42 tests of this area in Wine. There it also took over an
  old Tour, showed the map and a league, sold an upgrade, and cancelled a race.
- A Tour from a player's own computer. The three old files of the tests come from the former version of the game.

## Known limits

- Best times of the old Tour are only taken over if the statistics were on.
- If the process is killed in the seconds between the finish and the results, the race is lost.
  Closing the window is not affected.
- Once a World Tour reward is in the statistics, the file has version 2. The earlier 0.4.0 betas do not open
  it, keep it as it is, and show no statistics.
- The pictures keep the package name **Championship Tour** in the launcher.
