---
title: "MCRE-05 World Tour balance"
summary: "How the money, opponents and goals of the World Tour were chosen: a headless simulation of whole campaigns with the real race rules, the strength of the 64 drivers, places by money, the final numbers and what they do not prove."
category: evidence
status: current
tags:
  - world-tour
  - enhanced
  - balance
---

# MCRE-05 World Tour balance

The World Tour is new, so its numbers have no original to compare with. They were chosen with
[`mcr_world_tour_lab`](../../tools/world_tour_lab.cpp), a program that drives whole campaigns
without a window. It uses the game's own simulation, courses, cars, computer drivers, garage prices
and World Tour rules. It needs the player's own `datfile.dat`, so it is not part of the tests.

**What this can show:** whether a campaign can be finished, how many races it takes, whether money runs
out, and how these depend on the driver. **What it cannot show:** whether it is fun, or how hard it is
for a person. No person has played the campaign from start to end with these numbers.

## Method

A computer driver sits at the player's wheel, and a simple shopper spends the money after each race:
tires, motor and armor level by level, one front weapon, and a better car once it does not
come bare. After two failed attempts at a world the player races an earlier world for money, then
tries again. A run ends after 160 races.

Three things were needed before the results meant anything:

- The race handles a stuck computer car, but not one that it counts as a person. The lab does that part
  itself. Without it the player stood at a wall until the end.
- On Easy and Medium, computer drivers hold the throttle at 0.89 and 0.95. People press it down. The
  player always uses the values of Hard.
- The 64 drivers of the original differ a lot. `drivers` let each of them race eight courses with cars
  of equal worth. Their mean places reach from 1.3 to 7.0, with a median of 3.4. Four of them
  stand for four kinds of player:

| Driver | Mean place with equal cars | Stands for |
| --- | --- | --- |
| 26 | 6.4 | The weakest. Only one of the 64 does worse |
| 55 | 4.8 | Weak |
| 37 | 3.5 | Average |
| 13 | 1.4 | Strong |

**A race hardly varies.** Opponents, their cars and the grid of a world are fixed, and computer
drivers decide from what they see. Only pickups are drawn anew. The same driver in the same car
therefore often gets the same place again, in the lab and in the real game. A person learns and
varies, so the lab's counts of failed attempts are higher than a person's would be.

## Money and places

Mean place of driver 37 on Medium by the money in both sides' cars, over the first course
of each league (512 races, `matrix 1 37 1 5`):

| Player \ opponents | 11,500 | 20,000 | 32,000 | 48,000 | 66,000 | 88,000 | 115,000 | 150,000 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 11,500 | 4.5 | 7.1 | 7.5 | 7.2 | 7.8 | 7.9 | 7.9 | 8.0 |
| 20,000 | 2.6 | 5.5 | 6.4 | 7.9 | 7.4 | 7.9 | 8.0 | 8.0 |
| 32,000 | 1.4 | 1.9 | 3.1 | 6.5 | 6.5 | 7.4 | 7.6 | 7.8 |
| 48,000 | 1.9 | 2.0 | 2.2 | 3.9 | 5.8 | 6.8 | 7.6 | 7.5 |
| 66,000 | 1.0 | 1.1 | 1.9 | 1.6 | 3.4 | 5.1 | 6.9 | 6.9 |
| 88,000 | 1.0 | 1.0 | 1.1 | 1.9 | 1.8 | 3.6 | 6.5 | 7.2 |
| 115,000 | 1.9 | 1.9 | 1.8 | 2.1 | 1.4 | 2.2 | 2.8 | 5.0 |
| 150,000 | 1.0 | 1.5 | 1.9 | 1.6 | 1.9 | 1.6 | 2.5 | 4.0 |

With equal money the average driver comes 3rd to 5th. With 1.3 to 1.5 times the money, 1st or
2nd. With two thirds of it, near the end. So money matters, and a goal can be read as an amount of money.

## The numbers

[`content.cpp`](../../src/app/world_tour/content.cpp) has them all. In short:

| League | Opponents' cars are worth | Goals | World reward | League bonus |
| --- | --- | --- | --- | --- |
| A | 10,000 to 14,500 | Finish, 6, 5, 5, 4 | 2,000 | 2,500 |
| B | 17,500 to 24,000 | 5, 5, 4, 4, 3 | 2,000 | 3,000 |
| C | 26,000 to 32,500 | 5, 4, 4, 3, 3 | 2,200 | 3,500 |
| D | 34,000 to 40,500 | 4, 4, 4, 3, 3 | 2,400 | 4,500 |
| E | 42,000 to 49,500 | 4, 4, 3, 3, 2 | 2,800 | 5,500 |
| F | 51,500 to 60,000 | 4, 3, 3, 3, 2 | 3,200 | 6,500 |
| G | 61,000 to 68,000 | 3, 3, 3, 2, 1 | 3,600 | 8,000 |
| Moon | 70,500 to 77,500 | 3, 3, 2, 2, 1 | 4,000 | 10,000 |

- **Opponents** are worth the listed money on average, up to 20 percent more or less within a race. Their
  drivers are seven of the original's 64 for each league, and stronger ones come later.
- **Starting money** is the original's 11,500.
- **A replay** pays 25 percent of the race and of the world's reward.

### Why a replay is not only a share of the race

A race won or placed well pays 1,200 to 2,600 in the original's money, 1,850 in the middle. A quarter of
that is about 460, while the upgrades of the middle leagues cost 3,000 to 9,000. A player who needs one of them
would have to repeat 6 to 20 races. With a quarter of the reward added, a replay paid 930 (League A)
to 1,500 (Moon) on average, so an upgrade takes three to seven. The first completion pays four to five
times as much, so going on is worth more than going back.

The original also pays for lapped and destroyed cars. A car far above its league therefore earns more: the
best one won 5,300 to 6,000 in League C, World 5, in the real game. A replay there pays about 2,000.

## Results

Whole campaigns with the final numbers, two for each kind of player with different pickups:

| Computer | Player | Worlds | Races | Missed goals | Races for money | Hours |
| --- | --- | --- | --- | --- | --- | --- |
| Easy | 26, weakest | 39 and 37 | 160 and 160 | 82 and 83 | 39 and 40 | 6.4 and 5.8 |
| Easy | 55, weak | 40 and 40 | 63 and 98 | 16 and 40 | 7 and 18 | 2.5 and 3.5 |
| Easy | 37, average | 40 and 40 | 65 and 67 | 17 and 19 | 8 and 8 | 2.6 and 2.9 |
| Easy | 13, strong | 40 and 40 | 55 and 65 | 10 and 17 | 5 and 8 | 2.2 and 2.7 |
| Medium | 26, weakest | 26 and 24 | 160 and 160 | 90 and 92 | 44 and 44 | 6.5 and 6.5 |
| Medium | 55, weak | 40 and 40 | 135 and 83 | 65 and 30 | 30 and 13 | 6.6 and 3.3 |
| Medium | 37, average | 40 and 40 | 75 and 128 | 25 and 60 | 10 and 28 | 2.9 and 4.7 |
| Medium | 13, strong | 40 and 40 | 50 and 48 | 8 and 6 | 2 and 2 | 1.9 and 1.8 |
| Hard | 26, weakest | 18 and 21 | 160 and 160 | 96 and 95 | 46 and 44 | 5.3 and 6.5 |
| Hard | 55, weak | 40 and 40 | 127 and 154 | 61 and 78 | 26 and 36 | 5.2 and 6.2 |
| Hard | 37, average | 37 and 39 | 160 and 160 | 85 and 83 | 38 and 38 | 5.8 and 6.4 |
| Hard | 13, strong | 40 and 40 | 70 and 91 | 20 and 36 | 10 and 15 | 2.9 and 3.7 |

Median for all players but the weakest, on Easy and Medium:

| League | Worth of the player's car | Completed at the first try | First completion pays | Replay pays |
| --- | --- | --- | --- | --- |
| A | 15,250 | 98 % | 4,220 | (none needed) |
| B | 38,250 | 98 % | 4,670 | (none needed) |
| C | 42,200 | 100 % | 4,800 | (none needed) |
| D | 45,250 | 81 % | 5,140 | 1,170 |
| E | 52,250 | 91 % | 5,780 | 1,560 |
| F | 77,750 | 83 % | 6,470 | 1,390 |
| G | 79,700 | 88 % | 7,250 | 1,520 |
| Moon | 82,250 | 46 % | 8,120 | 1,500 |

- **Nobody runs out of ways to earn.** World 1 only asks to finish, a completed world can always be
  raced again, and a missed goal costs nothing.
- **A campaign takes about 50 to 80 races** for the average and strong driver on Easy and Medium, which is
  two to three hours of racing. One run of the average driver needed 128.
- **Difficulty rises to the end.** Most worlds of the first leagues fall at the first try. On the Moon it is
  about half.
- **The setting makes a difference.** On Hard, the strong driver still completes everything, and the average one
  got 37 and 39 worlds in 160 races.
- **The weakest driver does not finish** within 160 races, with a car worth more than those of the opponents.
  It leaves the road on some courses, which no money cures. On Easy it gets 37 to 39 worlds, on Hard about 20.
- **The last world is a wall for some.** It asks for a win. The lab repeats it with nearly the same
  result until an upgrade changes something. Of the 676 missed goals of the other three drivers, 430 are on
  the Moon and 181 of those in its last world.

The shopper is not clever. It trades a finished car for a bare better one, which costs it half of the
upgrades, and buys one weapon at most. A player who thinks about it should do better.

## The same in the real game

A driver at the player's wheel of the real game played through the menus, with purchases in the real
garage. See the [report](../../docs/MCRE-05-REPORT.md#whole-campaigns-in-the-real-game).

## Repeat it

```sh
cmake --preset release && cmake --build --preset release --target mcr_world_tour_lab
build/release/mcr_world_tour_lab extracted/asphalt-duell/datfile.dat drivers > drivers.csv
build/release/mcr_world_tour_lab extracted/asphalt-duell/datfile.dat matrix > matrix.csv
build/release/mcr_world_tour_lab extracted/asphalt-duell/datfile.dat campaign 2 > campaigns.csv
```

`campaign` prints one line for each race and a summary at the end. The 24 campaigns took 47 minutes on
eight processor threads, with other work going on.
