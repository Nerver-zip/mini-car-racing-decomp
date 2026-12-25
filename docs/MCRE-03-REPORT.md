---
title: "MCRE-03 Championship Tour: validation"
summary: "Record of the Championship Tour, which the World Tour (MCRE-05) replaced: what it added, how its economy, progress, save, screens and separate download were checked, how it compares with the original Championship, and what was not checked."
category: tracking
status: historical
tags:
  - championship-tour
  - enhanced
  - report
---

# MCRE-03 Championship Tour: validation

> **A dated record.** The [World Tour](MCRE-05-REPORT.md) has replaced this mode. The checks of the
> pictures and their separate download still apply.

The Tour is a second way to play the Championship: seven leagues on the Earth and
one on the Moon, progress saved after every race, and races that stay open. The
[player guide](WORLD-TOUR.md) of its successor explains what became of it, the
[decision record](decisions/0006-CHAMPIONSHIP-TOUR.md) says why it is built this
way. Its pictures are the first [asset package](decisions/0007-ASSET-PACKAGES.md), a
download apart from the game. This report says what was checked and how.

**The Tour is new behavior, not a reconstruction.** Nothing here is a claim about
the original game, except where a comparison with the original mode is named.

## Result

| Question | Answer | Evidence |
| --- | --- | --- |
| Can the whole Tour be played? | Yes. In the first version, a self-driven car drove all 80 races of one Tour through the menus, but did not win the Moon. The rules have not changed since. Winning the last race, the ending and the champion's map were played from a prepared save. | [Playtests](#playtests) |
| Can races be farmed? | No way was found. 16 unranked races in the long run and 50 prepared ones with a million credits changed nothing but best places. | [Economy](#economy-and-progress) |
| Are saves safe? | Tours survive restarts, a killed game, the switch, and restored backups. Damaged and newer files are kept. | [Saves](#saves) |
| Do the pictures arrive as a download of their own? | Yes, with a local update server and test keys. A game without them runs as always. The real release and its signature are the owner's steps. | [Separate download](#the-separate-download) |
| Is the original Championship unchanged? | Yes. 82 of 83 menu scenarios in Classic are equal to `main`. 18 race scenarios have equal states, sounds and saves. The remaining differences are pictures timed by the clock, and `main` shows them against itself too. | [Original](#the-original-championship) |
| Does the simulation change? | No simulation or race loop file changed. The state oracle was **not** run. | [Not checked](#not-checked) |

## Original and new

| Taken from the original | New in this project |
| --- | --- |
| Leagues, courses, rivals, points, prize money, qualification, grid | Which races are open, and that replays pay nothing |
| Race, results, rating, New League, GAME OVER and ending screens | One line of text on the results and GAME OVER screens of a Tour |
| Garage, vehicle selector, options and controls | The Earth, the league screens and the way between them |
| Five stages, driven twice in each league | Two rounds to choose from, with the places of both |
| Buttons, radio lamps, metal plates, fonts, pointer, sounds and the routes of the course maps | Nine computed pictures, signs built from the original's button and lamp, frosted glass behind the course map |
| Championship slot in the profile | `ChampionshipTour.json` |

## Economy and progress

Automated in tour_test.cpp, which goes
through the menus and `RaceSession` as the game does. Finishing orders are
prepared there.

- **Same campaign.** The same results give the same rivals, money, points and
  random stream as the original session after every race of a whole
  Championship, with unranked races in between and the Tour saved and opened
  again on the way.
- **Unranked races pay nothing**, whether finished, cancelled or failed, also with
  manipulated ledgers, and never move the campaign.
- **A result counts once.** Late, repeated and foreign results are refused.
- **A lost league** gives back the car, money and rivals of its start.
- **Every rival can be loaded.** All weapon sets a rival can own rebuild, so a valid
  Tour cannot become unreadable.

A separate review tried to break these rules with 300 random runs through the menus,
saving and loading after every step, and found no defect. Those runs are not part
of the test suite.

Races were also driven to the end in the real game. One campaign win paid 1,750
credits and 1,000 points, as its results table said. One won unranked race changed no
value of the campaign.

## Saves

- Every malformed file in the test is refused without a crash, and put aside under
  another name. A file from a newer version is left alone.
- In the game, a race was killed with `SIGKILL`. The Tour file had not changed, and
  the same race was next.
- Cancelling an unranked race left the file byte for byte the same.
- After a Tour, the original profile differs in one byte, the driver's last paint
  color. Every mode stores it.
- The launcher's switch was turned off and on again with a Tour under way. The
  original Championship appeared, then the Tour, and the file never changed.
- Launcher backups hold the Tour file and restore it
  ([launcher_lifecycle_test.cpp](../tests/launcher/launcher_lifecycle_test.cpp)).

## The separate download

| Check | Result |
| --- | --- |
| An older launcher installs the new game | The installer of `main` put this game into a new installation. No pictures came with it, and the game ran. |
| The launcher offers the pictures | It looked at a local update server, offered "Championship Tour", installed it in one step, and the Tour opened with its save. |
| Released launchers and the new feed | The feed reader of `main`, the same as in 0.4.0-beta.3, accepts a signed feed with the package and does not see it. |
| No package, one with a file cut short, and one with another layout | The game starts. **Continue Tour** says "Championship Tour is not installed! See the launcher!", and the save stays byte for byte the same. |
| Damage, withdrawal, replacement, repair, removal, an open game | Automated in [launcher_assets_test.cpp](../tests/launcher/launcher_assets_test.cpp). |
| Packing | The last part of `package.sh` ran with a local build: the setup program contains the package, and the zip has the same bytes each time. The build containers were not available. |

The game program is 5.5 MB smaller, and the package is a download of 4.2 MB.

## Playtests

All on Linux, on a private display and without sound output.

| Run | Result |
| --- | --- |
| Whole Tour, self-driven, first version | 95 campaign races and 16 unranked races with a strong car, at 16 times the speed, with the game closed and opened between races. It qualified from leagues A to G at the first attempt. It drove the ten Moon races twice without winning the title, and the Moon started again both times. The run ended at its limit of 95 races. The save was compared after every race. |
| Short runs, self-driven, final version | Ten campaign races and one unranked race in Leagues A, B, G and on the Moon, with the pictures from the asset package. One run qualified from League G and went on with the Moon. |
| End of the Tour | The last Moon race, the original ending and the map with "Champion". |
| League changes | New League, then the map with the next league blinking. After League G the Moon has its sign and a way of dots. GAME OVER leads back to the first race of the league. |
| Keyboard | Every open sign and button can be reached at all 81 stages of a Tour (automated). Enter, Escape and the arrows were also used in the game. |
| Side screens | Upgrade, Select car, Options and Controls return to the league they were opened from. |
| Picture | 640x480, 1280x960 and a 1280x720 widescreen window, the software renderer, original and enhanced artwork. |

The self-driving code is a private test build and not part of this repository.
It says nothing about how hard the Tour is for a person.

Playing changed the design. These problems were found and fixed:

| Seen | Changed |
| --- | --- |
| The first map was one landscape with a road from league to league. It did not show how far apart the leagues are, or that the last one is the Moon. | The Earth with the Moon beside it. |
| Ten signs stood along a road, although a league has only five stages. | Five signs, two rounds, and a closed circuit that is driven twice. |
| A league was one kind of land, although its stages are not. League B was an amber canyon, but two of its stages are lava. | Every region has the country of its stage. All 40 stages were looked at for this. |
| Buildings, cliffs, a tunnel and a lava stream covered parts of the road. The owner saw it on the Moon and in League C. | The road is in sight all the way round in every league. The art tool now looks at 7,500 places on each road and finds nothing in the way. |
| The original circuits, drawn small on the landscape, looked pasted on. | Models of what stands in the stages, lit like the land around them. |
| An unranked race's results looked like a paid race. | A plate says "Unranked race!". |
| GAME OVER looked as if the Tour was lost. | A plate says "Back to League C!". |
| The texts were whole explanations, which the original never gives. | A name and a few words, as the original describes its cars: "Stage 2. Next race!" |
| *Left* on the first sign jumped to a button. | Left and right stay among the signs, the rounds or the buttons. Up and down lead from one to the other. |
| The player's car stood on the map and drove from sign to sign. The owner found it unnecessary. | Lamps and dots show the progress. |
| Without the car, nothing on a league screen moved, and nothing showed the shape of a stage. | The original's course map, drawing its route. |
| The landscape behind that route clashed with the league's own. | Frosted glass: the league's picture, blurred and darkened. |
| A launcher backup did not contain Tours. | It does. |
| The pictures were part of the game program. New maps, cars and skins are planned, which cannot all be in it. | An asset package with its own version and release. |

## The original Championship

`main` and this branch ran the same scenarios in **Classic at 640x480**, with
every Enhanced feature off. Pictures, screen states, sounds and saved profiles
were compared.

- 82 of 83 menu scenarios are equal, with 1,645 pictures. Ten of them stop early, in
  both builds at the same step. Six wait for a notice that the game no longer shows.
  Four need the profile that an earlier scenario leaves behind.
- One of these, a network menu, differed in one picture while other scenarios ran at the
  same time. Run alone, it is equal.
- One scenario records a live animation by the clock. It also differs between two
  runs of `main`.
- 18 more scenarios start a race. States, sounds and profiles are equal in all of
  them, and every picture in eight. In the other ten, only pictures of the running
  race differ, since they are taken by the clock. Two runs of `main` differ in the
  same scenarios.
- Repeated lines in the state log were counted once. Their number depends on the
  speed of the computer.

With Enhanced on and the Tour off, the setup and game menu have the controls of
`main`. The remaining differences there are animated lamps and the pointer.

| | Original Championship | Championship Tour |
| --- | --- | --- |
| Next race | Decided by the game | The blinking sign, or any race already driven |
| Progress | League and rank as text | Lamps and places on the signs, one dot for each race |
| Course map | 256x128, in front of a landscape | 160x80, on glass, also for stages that are only pointed at |
| Saved | At promotion | After every race |
| Not qualified | Game over, load the last save | The league starts again |
| Players | One to four, and LAN | One |

## Tests

| Check | Result |
| --- | --- |
| `dev` preset | 257 of 257 pass. 64 of them skip, since they need original assets or captures. |
| `core` preset | 242 of 242 pass, 61 of them skip. |
| `check_docs.py`, `mcr_preservation_audit.py --check`, `mcr_frontend_transition_coverage.py --check` | pass |

New tests: `championship-tour` (rules, economy, save) and
`championship-tour-screens` (layout, pictures, keyboard, lamps, drawing, a missing or
damaged package), `asset-package` (what a game accepts) and `launcher-assets`
(download, update, repair and removal, and that the committed package is up to date).
None needs the original game.

## Not checked

- **State oracle.** The recordings of the original were not on this computer, so
  the differential tests skip. That no simulation file changed is the only evidence
  here.
- **Windows.** Not built and not run.
- **A real release of the asset package.** Its workflow, the GitHub download and the
  production signature. The desktop suite `launcher_e2e.py` needs containers that
  were not available.
- **A gamepad in the hand.** It uses the same movement as the arrow keys, which was
  tested.
- **A person playing all 80 races.** Difficulty and pace need the owner's opinion.

## Left as it is for now

The owner was asked about these points and wants no change for now:

1. The name is "Championship Tour".
2. Unranked races pay nothing.
3. A lost league starts again and costs nothing.
4. The Tour is on by default in Enhanced.

Possible next steps, none started: a Tour for several players, which needs the
answers in the [decision record](decisions/0006-CHAMPIONSHIP-TOUR.md#multiplayer),
best times on the signs, and courses beyond the original leagues.
