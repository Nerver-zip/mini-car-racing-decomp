---
title: "MCRE-02 high definition and texture enhancement: validation"
summary: "What the complete Enhanced graphics feature covers, how it was compared with Classic, the original and the proof of concept, what it costs, and what was not checked."
category: tracking
status: current
tags:
  - enhanced
  - rendering
  - textures
  - report
---

# MCRE-02 high definition and texture enhancement: validation

Enhanced can draw the whole game at the resolution of the window, fill a wide
screen and use sharper artwork that the player's computer makes from the
player's own game files. Classic is unchanged. This report says what was
checked and how. The [player guide](GRAPHICS.md) explains the feature, the
[plan](MCRE-02-PLAN.md) its architecture and the
[coverage matrix](MCRE-02-PLAN.md#coverage-matrix), and the
[proof of concept report](MCRE-02-POC-REPORT.md) the validated experiment that
sets the minimum quality.

**An Enhanced picture differs from the original on purpose.** Every comparison
with the original below uses Classic at 640x480. Enhanced is judged against
Classic: same scene, same positions, same moment.

## Result

| Question | Answer | Evidence |
| --- | --- | --- |
| Is Classic unchanged? | Yes. 109 race frames and nine state traces are byte-identical to the build before this work. | [Classic](#classic-is-unchanged) |
| Does Enhanced change the simulation? | No. The state oracle is certified against the original, and no compared race, screen state, sound request or save differs. No simulation source file changed. | [Simulation](#enhanced-does-not-change-the-race) |
| Is everything covered? | Every archive entry has a treatment. 35 league courses, 5 Moon courses, 11 Fun worlds, 104 cars and every menu state were looked at in Full HD. | [Coverage](#coverage) |
| Is it at least as good as the proof of concept? | Same detail at the same moments (8.39 against 8.44), less shimmer (0.89 against 1.17), a third of the storage. | [Quality](#quality-against-the-proof-of-concept) |
| What does it cost? | A median of 2.3 ms per frame in Full HD on an integrated graphics card, and 5.8 GB for all artwork. | [Cost](#cost) |
| Does it ship? | Linux and Windows packages build with the generator and all licence texts, and the tests pass on native Windows. | [Packages](#packages-and-platforms) |

## Classic is unchanged

Observed on the final code against the commit before MCRE-02 (`01f1fd8`):

- **Replayed original recordings.** Nine recordings of the original game (courses
  0, 4, 10, 21, 24 and 27) were replayed in both builds. All 109 captured frames
  and all nine state traces have the same bytes.
- **Against the original itself.** Ten frames of five of those recordings were
  compared with the original's own frames in RGB565. Between 99.72% and 100% of
  the pixels are equal. The rest are digits of the best time,
  which the replay does not carry, and of the last hundredth of the running time.
  In one frame of course 10, the arrow that marks the car under the bridge is also
  at another point of its fade. The build before MCRE-02 has the same differences.
- **Menus.** 100 menu and race scenarios ran in both builds. In 93, every menu
  picture, screen state, sound request and saved file is equal. Six wait for a
  "mode not supported" notice that both builds no longer show, so they stop at
  the same step. One records a live animation by the clock, which the older build
  does not repeat either.

## Enhanced does not change the race

- No file under `src/simulation` or `include/mcr/simulation` changed. Drawing
  reads the state.
- **State oracle**, against recordings of the original game: **certified**. On
  `1c1f252` the unfiltered certification profile passed all 148 cases, strict
  repeats included, with 0 invalid and 0 diverged (`certified=true`).
  The runner logs of the older recordings had been removed from this computer on
  2026-12-21, so the 149 recordings that need them were made again on 2026-12-22
  with the canonical game, each in its own isolated run. The four observer
  builds have the same SHA-256 as those of the older recordings. Three runs missed
  a timed menu click, never reached a race, and were repeated.
- **League courses.** Laps with the autopilot on all 35 courses gave 2,401 equal
  simulation rows each in Classic, on whole original pixels and in Full HD.
- **Other modes.** An eight-car Versus race, split screen with two, three and four
  players, and the Fun worlds agree with Classic in state, sounds and saves.
- **Widescreen.** The visible width is not an input of the simulation. The
  eight-car race is identical with and without it.
- **LAN.** A Classic host and an Enhanced guest raced twice (3,943 and 1,460
  ticks, 195 contacts between cars). Both computers agreed on every tick. With both
  peers drawing on the Iris Xe in Full HD, in two network namespaces joined by a
  virtual cable, all four timing limits of the test hold:

  | Host and guest | Ticks per second | 99th percentile of waiting (limit 100 ms) |
  | --- | --- | --- |
  | Classic and Classic | 120.1 and 120.0 | 0 and 0 ms |
  | Classic and Enhanced | 120.2 and 120.0 | 36 and 0 ms |
  | Enhanced and Enhanced | 120.0 and 120.0 | 0 and 0 ms |

  With software OpenGL instead, Enhanced held 118 ticks per second and waited 103
  to 115 ms, over that limit. A computer without a graphics card should host or
  join LAN races in Classic.

### Same picture on whole pixels

With **High resolution rendering** off, the new renderer draws the original pixels.
With original artwork in a 640x480 window it must therefore give the Classic
picture. That checks positions, order, layers and timing.

| Scenes | Largest share of differing pixels |
| --- | --- |
| 35 league courses | 0.57% |
| 5 Moon courses | 1.2% |
| 11 Fun worlds | 1.2% |
| Ghost, destruction and finish scenarios | 0.59% |

The differences are rounding along the edges of cars, in smoke and in translucent
boxes. They are not deviations from the original: this mode is not Classic.

`python3 -m analysis.qa_harness.enhanced_graphics race` and `menus` repeat these
checks; see the [harness documentation](QA-HARNESS.md).

## Coverage

The [coverage matrix](MCRE-02-PLAN.md#coverage-matrix) lists every archive entry.
The test `hd-art-catalog-local-asset` fails when an entry has no treatment.

| What | How it was checked |
| --- | --- |
| 35 league courses, 5 Moon courses, 11 Fun worlds | The whole enhanced map was looked at beside its measurements, and two or more moments in the game in Full HD |
| Course page borders | Colour steps across page borders are 3% to 9% above those beside them, and 11% to 17% on the Fun worlds 41, 45 and 49. None is visible |
| 8 cars with 13 skins | All 104 in the game |
| Menus, garage, shop, league screens, boxes, pointer | 118 scenarios with every menu state, in Full HD and on whole pixels |
| HUD | Time Trial, Versus, Fun and split screen variants |
| Weapons, pickups, damage, explosions, smoke, sparks | Fun and Versus scenarios for each weapon and item |
| Intro and ending | Played in Full HD |

Entries without generated art, each for a stated reason: movies (heavily
compressed, generated frames would flicker), course preview routes (drawn as
lines) and fonts (their stored coverage gives sharp edges).

### Window sizes and combinations

All 16 combinations of the four features draw a coherent picture. These sizes were
checked: 640x480, 800x600, 1024x768, 1280x720, 1280x800, 1900x1000, 1920x1080,
2560x1440, 3440x1440, 3840x1080, and the narrow 640x900 and 900x1200. Clicks reach
the right control after resizing, and on a second monitor scaled to 150%.
All twelve cases
of the gamepad harness pass in borderless full screen with every feature on:
menus, garage, Championship, Versus, Fun, four players, reconnecting and results.
Widescreen ends at 1140 original columns, a little wider than 21:9. A 32:9 monitor
shows bars, because further ground was never drawn for the original.

## Quality against the proof of concept

The final build was run to the ten moments whose pictures the proof of concept
kept (course 0, same car). *Fine detail* is the standard deviation that remains
above a blur of one pixel.

| Tick | Proof of concept, 4x art | Final, 2x art |
| --- | --- | --- |
| 700 | 8.44 | 8.39 |
| 900 | 7.60 | 7.61 |
| 1128 | 7.09 | 6.89 |
| 1500 | 7.00 | 6.92 |

The pictures differ by 2.5 to 2.7 of 255 on average. *Shimmer*, the change that is
left between frames after removing the camera motion, is 0.89 against 1.17
(36 frame pairs, measured the same way in both).

Two problems of the experiment are solved: strokes on noisy snow and water, and
its single course and car. One remains: **very small lettering**, such as the STOP
sign, is sharper but not more readable, and its shapes are partly invented.

## Cost

Intel Iris Xe (Tiger Lake GT2), 8 threads, 15 GB of memory, Mesa. Offscreen,
without vertical sync, waiting for the graphics card in every frame. All builds
were measured one after the other on the same day, course 0, autopilot.

| Drawing one frame, ms | 1920x1080 median | mean | 99th percentile | 2560x1440 median |
| --- | --- | --- | --- | --- |
| Classic, enlarged | 1.85 | 2.22 | 4.42 | 1.95 |
| Proof of concept, mode D | 2.02 | 2.67 | 7.69 | 2.80 |
| Final, without texture filtering | 1.54 | 2.00 | 5.29 | 1.96 |
| **Final, everything on** | **2.34** | **2.90** | **7.48** | **3.50** |

At 60 frames per second a frame has 16.7 ms. After the first frame, which loads the
scene, no frame took longer than 12 ms.

| At 60 frames per second | Classic | Sharp, original art | Everything on |
| --- | --- | --- | --- |
| Processor, share of one core | 17% | 12% | 11% |
| Graphics card, share of its time | 3% | 5% | 10% |
| Time to the first picture of a race | 0.13 s | 0.25 s | 0.38 s |
| Highest process memory in a race | 122 MB | 212 MB | 168 MB |
| Graphics memory reported by the driver | see below | 188 MB | 272 MB |

The shares are calculated from the time per frame. The driver reports 1.3 to
2.6 GB of graphics memory for Classic in these offscreen runs, rising with time.
The build before MCRE-02 does the same.

**Changing screens.** Five Moon races in a row with their menus, on software
OpenGL, where artwork counts as process memory: Classic stays between 305 and
338 MB, everything on between 686 and 946 MB, without growth from race to race
(946, 946, 848, 882, 882 and 832 MB at most).

| Artwork at 2x | Files | Size | Iris Xe | GTX 1060 |
| --- | --- | --- | --- | --- |
| Race graphics | 57 | 14 MB | a few seconds | with the cars |
| Menus and garage | 86 | 61 MB | 1.5 minutes | with the cars |
| Cars | 104 | 19 MB | 45 seconds | 52 seconds for all three |
| League courses | 35 | 3.7 GB | about 2.3 hours, 4 minutes each | about 35 minutes, 1 minute each |
| Fun worlds | 11 | 1.0 GB | about 40 minutes | about 10 minutes |
| Moon courses | 6 | 0.9 GB | about 35 minutes | about 10 minutes |
| **Everything** | **299** | **5.8 GB** | **about 3.5 hours** | **about 1 hour** |

The launcher counts in units of 1024 and shows 5.4 GB for the total. The first
three groups were timed whole. For the courses, the speed of the first four
minutes on an idle machine was scaled to the known amount of work; on the GTX
1060 (Ryzen 5 1400, 8 threads) that of the first 100 seconds. A course is usable
as soon as it is ready, and the rest can wait.

**NVIDIA cards.** Up to `0.4.0-beta.3` a GTX 1060 needed about 5 hours. The
network reads 37 KB of weights for every pixel, which that card did slowly: it
was busy all the time, but used under half of its power. The shader now makes 2x2
pixels at once and reads the weights once for all four.

| One page through a network, 576x576 | Before | After |
| --- | --- | --- |
| GTX 1060, driver 580.196.11 | 1869 ms | 222 ms |
| Iris Xe, Mesa 26.3.1 | 927 to 933 ms | 906 to 939 ms |

The artwork is the same: on the GTX 1060, 249 files made by both versions (race
graphics, menus, cars and two courses) are identical byte for byte. So are test
pictures of five sizes on both cards. Finished artwork stays valid. The shader's
layout for NVIDIA is chosen by the driver's vendor name; other cards use the one
that suits Intel, and AMD has not been measured.

**Trade-offs.** *Enhanced texture filtering* costs about 0.8 ms and is the first
thing to turn off on a slow computer. 4x art takes four times the space and time
and is barely visible in Full HD, so 2x is the default. On software OpenGL, Full
HD takes about 130 ms per frame; such computers should use Classic or a small window.

## Making the artwork

- Made only on the player's computer, from the player's files, which are opened
  for reading. Nothing is downloaded. The packaged Linux program made the race
  group in a container without network, graphics card or write access to the
  game files.
- **Reproducible:** making 248 files again on the same graphics card with the
  final build gave identical files. The processor and the graphics card differ by rounding in the files that
  a network makes.
- **Interruption:** a stop, a crash or a killed process keeps every finished
  picture; the next run goes on with the next one. Damaged, cut off and outdated
  files are refused, reported and replaced by the original art.
- Launcher: choices, generation, progress, stop, continue, removal and comparison
  pictures were driven with real clicks on a private display.

## When something fails

If a computer cannot draw Enhanced, the game starts in the Classic picture and logs
the reason. The same happens in the middle of a race. With a failure injected at
one tick, every later frame equals Classic byte for byte in Time Trial, Versus and
four-player split screen.

## Packages and platforms

Both packages were built from commit `08b348b` in the pinned images, without
network. All six checksums are right, and the notices contain the BSD-3-Clause
licence of the network weights. The packages contain no original or generated art.

- **Linux:** the packaged game made the race group in a plain `ubuntu:24.04`
  container, on the processor. 49 of 57 files equal those of the graphics
  card, 8 differ by rounding.
- **Windows, under Wine:** the packaged game named its device, made, listed and
  removed the race group (48 equal, 9 by rounding). The Windows and Linux viewers
  of `1c1f252` drew identical Enhanced frames at three moments of a race.
- **Native Windows** (Windows Server 2025, [CI run 51187832743](https://github.com/Nerver-zip/mini-car-racing-decomp/actions/runs/51187832743)
  on `4316766`): the native build passed its 225 tests, where those that need the
  original game skip themselves. All 136 tests of the cross-built bundle passed
  under PowerShell 5.1 and 7, and the packaged game and launcher start. Two new
  tests had failed on Windows before, because they deleted a file they still
  had open. Ubuntu 26.04 and Fedora 43 passed in the same run.
- **Settings of older versions** keep working; the four features are new keys.

## Not checked

- **Enhanced pictures on native Windows, and any graphics card other than the Iris
  Xe.** On a GTX 1060 only making the artwork was measured, on Linux. The Windows machines of the CI have neither the original game nor a
  graphics card.
- A visible window on a real desktop, a physical second monitor and hand-driven
  play. Runs used private displays.
- LAN with Enhanced between two physical computers.
- The German version of the game, which is outside the project's scope. Its
  banners are made, but no player sees them.

## Evidence

Pictures and recordings contain original art, so they stay in the ignored folder
`analysis/raw/mcre-02`. `README.md` there is the index. `poc/` keeps the evidence
of the experiment and `final/` that of this version. A selection is attached to
[pull request 39](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/39).
