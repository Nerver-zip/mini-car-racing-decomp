---
title: "MCR-15 native Championship gameplay smoke"
summary: "Private-Xvfb native gameplay routes for Championship setup, race lifecycle, Moon Load and local split-screen launch, with top-level window identity checks."
category: evidence
status: current
tags:
  - mcr-15
  - championship
  - native-smoke
  - window-lifecycle
---

# MCR-15 native Championship gameplay smoke

## Scope and method

`analysis/qa_harness/championship_smoke.py` drives the native application with
ordinary XTEST mouse and keyboard events on a private `xvfb-run` display. It
copies each synthetic or prepared profile into a timestamped directory under
ignored `analysis/raw/mcr15/native-smoke/`. It never passes the prepared Moon
save to the application directly; it loads only the isolated copy. The script
sets `MCR_FRONTEND_STATE_LOG` and `MCR_WINDOW_TRACE`. Local runs also set
`MCR_QA_VERSUS_LOG` and `MCR_QA_VERSUS_MOTION` for read-only telemetry.
The application receives no scripted race replay or state injection.

The runner checks the one mapped root-level X11 window every 50 ms with
`XQueryTree` / `XGetWindowAttributes`, then checks the window XID reported by
the input helper after each click or key. Screenshots come from the private
Xvfb display through Pillow `ImageGrab`. These checks establish X11 identity
within the isolated test. They do not establish monitor placement or compositor
behavior on a user's desktop.

The normal route set is selectable with `--route` and `--difficulty`:

```sh
python3 analysis/qa_harness/championship_smoke.py --probe-xvfb
python3 analysis/qa_harness/championship_smoke.py --route single-new --difficulty medium
python3 analysis/qa_harness/championship_smoke.py --route moon-load
python3 analysis/qa_harness/championship_smoke.py --route local-2
python3 analysis/qa_harness/championship_smoke.py --route local-3
python3 analysis/qa_harness/championship_smoke.py --route local-4
```

`--route all` runs Single Player New, prepared Moon Load, and local rosters of
one through four seats. The Single Player path uses New Championship, buys the
initial car through the menu, launches Race 1, exercises pause/resume/cancel,
acknowledges results and rating, returns to the game menu, and starts Race 2.
The Moon route selects the prepared Load Championship through the frontend and
launches its next race. Local routes assign 1–4 drivers through the profile,
buy each initial car, launch a Championship race, press separate throttle
bindings, release them independently, cancel and return via results and rating.
Each route runs in its own Xvfb and receives a private profile path.

## Infrastructure result

**Observed pass.** On 2026-12-13,

```sh
python3 analysis/qa_harness/championship_smoke.py --probe-xvfb
```

created an isolated Xvfb display with a private temporary Xauthority file,
observed no application windows before capture, and saved a 640×480 screenshot.
The evidence is in
`analysis/raw/mcr15/native-smoke/20261213T125750.506757Z/probe/`.
The source Moon profile is ignored under `analysis/raw/`, and
`git check-ignore` confirmed that the run outputs are ignored as well.

## First-build gameplay result

The first available development executable had SHA-256
`0c58a1ef8af20999462c4425be924aa615a8f328692dee729eb329d7e3d769a7`. It used
the canonical local DAT SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4` and
font SHA-256
`0439c48034e4cfb2413acbf20d6f34bb7f278e63180478cc6ba01895ff5ac0ac`.

**Observed partial route.** The normal Single Player New path reached the
Championship game menu and bought its initial car. The menu screenshot is
`analysis/raw/mcr15/native-smoke/20261213T125520.396173Z/single-new/single_game_menu_race1.png`.
The 2-seat local route reached player 2's Championship game menu; see
`analysis/raw/mcr15/native-smoke/20261213T125826.691268Z/local-2/` and its
`states.txt`. Both Start actions failed during race dispatch with:

```text
mcr_race_viewer: race opponent scene count exceeds the supported roster
```

The game window XID disappeared after the failed dispatch, which the monitor
reported. This is a failed smoke run, not a passing lifecycle result. It
matches the known incomplete first-pass build and leaves race entry, results,
rating, Race 2, Moon Load, local 1/3/4, and candidate window continuity
unverified here.

## Corrected native path

The initial dispatch count limit was removed for eight-car circuit races.
The first corrected runs captured some old menu frames before software GL
presented a race. These screenshots were excluded. The runner now waits
for a rendered race and explicitly checks the Pause heading and dark band
on entry and their disappearance after resume. Checking image differences
alone had allowed mislabeled pause/resume screenshots. A failed run also
queried a disappearing unmapped X helper. The monitor now takes a consistent
snapshot of mapped children and serializes it with screenshot acquisition.

On the corrected debug build SHA-256
`df5665783ab3825ab70b84fb7f17c177aa57ac9d877012dd59fe4ba02218d70b`,
the following private runs passed on a 640×480 isolated X11 screen.
All paths are relative to `analysis/raw/mcr15/native-smoke/`. Each folder
includes metadata, frontend states, process output, window IDs, private
profile hashes and screenshots. This build predates the final lunar queue
and pad corrections. These runs test navigation, input and presentation.

| Run | Route | Observed |
| --- | --- | --- |
| `20261213T132513.948085Z/single-new` | Medium, one human | Buy, launch, pause, resume, second pause, cancel, race results, overall rating, Race 2 garage, launch. X11 4194362 throughout. |
| `20261213T131336.044437Z/moon-load` | Prepared League H | Normal picker, saved garage, launch on the lunar course. |
| `20261213T133210.434258Z/local-1` | Medium local | One human accelerated at tick 378, then canceled through both panels. |
| `20261213T132902.429844Z/local-2` | Medium local | Both drivers had throttle and speed from ticks 366 through 420, then only the first had throttle at 426. Both panels returned to the first garage. |

The earlier Single Player cancellation at `20261213T131215.908284Z`
showed 1700 credits after buying the car and 1900 for race two. The
eighth-place award was applied once. This is a cancellation observation.
The isolated display cannot establish physical monitor placement, real
keyboard rollover, compositor focus behavior, or Wayland surface continuity.

### Three and four local seats

The subsequent dev executable SHA-256
`ec5cba01d7ab324e546d82184049da0d4718504eeabab75e5fd6ef3b27023a3b`
passed Medium local runs `20261213T133325.312315Z/local-4` and
`20261213T133626.423218Z/local-3`. For each, the X11 window remained
the same across launch, pause, cancel, results, rating and the next garage.
The passive motion log in each directory records all local rows at throttle
1 and speed 0.244090368 at tick 366. At 396 only row 0 has throttle 1,
with speed 1.343738. The other human rows have throttle 0 and speed
1.10688077. This establishes simultaneous input and selective release on
the native build. It does not prove the original layout or physical devices.

An earlier four-seat test sent each key via a new process and missed the
simultaneous sample. The harness now groups events with XTEST and checks
the actual sampled inputs. It also protects window enumeration from
destruction between query and attribute reads, which had triggered an
X11 BadWindow error in a previous run.

The Medium four-seat run `release90-live-four-checked/local-4` used
release SHA-256
`8496e96853ca5ab97ddc93838920149037ea88f9096953df023e82f467a03e25`.
The XTEST events went through the application's live keyboard input path.
Throttle was held by all four drivers at tick 474, only the first at tick
558 and none at tick 582. The runner now requires each sample to come from
a later tick than the preceding phase, so it cannot satisfy a release
check with an earlier sample. The same XID remained visible through
cancellation and the return to the garage. The disposable profile hash
also stayed the same. Physical keyboard rollover remains unverified.
The one-seat control `release90-live-one-checked/local-1` similarly
recorded throttle at tick 462 and release at tick 558, with the same XID
and unchanged disposable profile through the return.

### Release menu comparisons

Run `20261213T134618.704247Z` used release SHA-256
`5926d04327f77577fbe8b8b3dfe96d86132129ef23436b67b2676660f97e017e`.
All six desktop routes passed on this build before the split-screen bounds
correction. New used the same Alpha name as the original. Load used the
route test's Easy H snapshot, SHA-256
`da205e57cba206fb510c4fe86f5f43a9a2f3fcb3ed0cd716c44a815e3b44a1af`.
The runner now generates that file in memory with
`build/core/mcr_championship_route_tests --snapshot 7`. An older metadata
record said Medium on the load route because the command-line option was
logged even though the saved difficulty overrides it.

These are counts of differing RGB565 pixels from
`analysis/scripts/compare_frontend_frames.py` (`compare_images`).
The original screen starts at (0,0) in the 1024×768 private X server.
Use the first 640×480 pixels without scaling, shift or masking. The native
frames are `single-new/single_game_menu_race1.png` and
`moon-load/moon_game_menu.png`. The preview and pointer phases were
not synchronized. Compare these as static panels, not animation matches.

| Original run and picker time | Full 307200 | Stats 19200 | Preview 32768 | Controls 35200 |
| --- | ---: | ---: | ---: | ---: |
| Medium New `20261213T123701Z-3820800` 150 s | 525 | 0 | 321 | 204 |
| Medium New `20261213T124220Z-3827216` 150 s | 1162 | 0 | 955 | 207 |
| Easy H `20261213T130352Z-3849530` 128 s | 416 | 0 | 416 | 0 |
| Easy H `20261213T130708Z-3852559` 128 s | 4120 | 0 | 3977 | 143 |

Half-open crops in the same order are (64,106)–(264,202),
(329,93)–(585,221) and (0,425)–(640,480). The stats include the
credit, points, rank and league rows. Both previews showed the expected
course. These checks do not compare a race frame or audio device.

## Repeat after split viewport correction

Release SHA-256
`8fea27a303a38b93057fd5cc417352ee260fd08efd2907598d401c19162baa5a`
passed all six routes under `20261213T141020.689552Z` with the
[recovered split rectangles](MCR-15-VIEWS.md). The native X11 window
stayed unchanged within each route. The held-input captures for two
and four players showed separate views between the status strips.
The narrow HUD still compresses horizontally. This run used isolated
X11 and provides no physical monitor, compositor or audio verification.

```sh
python3 -m analysis.qa_harness.championship_smoke --exe build/release/mini-car-racing --route all
```

### Earned League H load

An Easy Single Player season on release `mcr_versus_tracks` SHA-256
`9777371a7c298254f84eb29db86f14be3d8d16d1d17f022b8c20d4ab6223308d`
produced seven promotion files with pilot 24 and seed 10000. The pilot
used keyboard decisions and garage actions throughout. The League H
checkpoint SHA-256 was
`c9d171f228d265b70e2a42725bd6743f9dd1a7ae154183738597dea849ac3e25`.

```sh
dir=analysis/raw/mcr15/earned
build/release/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
  --season --record-promotions "$dir" --max-ticks 60000
python3 -m analysis.qa_harness.championship_smoke --route moon-load \
  --exe build/release/mini-car-racing --moon-profile "$dir/league-7.ini"
```

The first command exits 1 after a final loss, with 80 completed races.
Use a fresh output directory. Run `20261213T142233.661041Z` started
the release executable in a new process with a private profile copy.
Driver Alpha's picker selected Load Championship. The menu showed Moon,
68150 credits, zero points and the correct preview. Start launched the
eight-car grid on the lunar terrain and preserved the X11 window.
The earned save came from the native race driver, separate from the
[prepared original loads](MCR-15-RESTORE.md).

Run `20261213T143804.153026Z` repeated all six routes with the
[corrected release executable](MCR-15-ENDING.md#prepared-native-playback)
and the same earned checkpoint. Each route passed its input and
window checks. Use `--route all` with the same `--moon-profile` option.

Run `earned-load89/moon-load` used the profile written by the completed
`season73-single/single-new` desktop campaign. The source profile had
SHA-256 `d6ba81ae70ca1544516ad98960a94e505c510b9b7b623077f7fe802d8575c26f`.
The release with SHA-256
`8496e96853ca5ab97ddc93838920149037ea88f9096953df023e82f467a03e25`
loaded its private copy in a fresh process through the normal driver picker.
The launch trace identified course resource 35, the first course of the
final league. The XID stayed `0x40003a` through launch. The source profile
and its copy were byte-identical after the test. This run used normal
inputs and did not supply a replay seed or scripted racing controls.

## Complete native desktop seasons

Runs `season14-single/single-new` and `season14-local/local-2` used release
SHA-256 `18f937a3a936419bb7d64eeba176856b72dd6437ef301a566a9adb3b95a64a32`.
Each started a fresh Easy Championship in one process on its own private
X11 display. The harness selected the drivers, purchased the first cars,
clicked later upgrades, passed the controller to the next local buyer and
acknowledged the race, rating, elimination and promotion screens. The
normal frontend launched all 80 races and returned to the main menu.

The [desktop runner](../qa_harness/championship_smoke.py) uses QA input.
Seed 10000 and recorded held controls drive the simulation. The runner
never writes ranks, car positions, money or outcomes. It renders a race
sample at tick 480, saves both result screens and compares every result
row and the promotion area of each profile with the [season journal](../qa_harness/championship_season.py).
These are accelerated native route checks with dummy audio. They establish
neither physical keyboard rollover nor sustained interactive frame rate.

| Easy route | Updates | Result rows | Upgrades | Promotion writes | Final points | X11 samples | Elapsed through last sample |
| --- | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| Single Player | 1,357,689 | 640 | 15 | 7 | Alpha 5400, closest CPU 5300 | 23,723 | 1206.880 s |
| Two local | 1,412,806 | 640 | 30 | 0 | Alpha 5000, Bravo 4400, closest CPU 4300 | 38,839 | 2016.189 s |

Each display retained XID `0x40003a` and SDL window ID 2 within its
own process. The two independent displays happen to reuse these numbers.
The local route required Bravo's elimination notice after race 80 and
before the [film](MCR-15-ENDING.md#desktop-playback-after-eighty-races).
The SP profile advanced after races 10–70 and retained H after the title.
The local profiles kept their initial Championship bytes throughout.

The journal generator had SHA-256
`84c497cf1019508546a5a877a7017b5810c9b10438004e9f5eb35d1eb754a934`.
The Single Player journal digest was
`798498b7158f9e47a86cefabf073c02d22cf4d9d13b897e33c73ffb53a0198cc`
and the two-player digest was
`9a7b62e7e4eb8e87ead7e21b5fb0a65cbc459bc6ba74702ebafcdf2a0fce5204`.
The [reproduction steps](../../docs/QA-HARNESS.md#complete-championship-seasons)
use fresh output directories. Compare the separate `season.json`
reports and keep the raw captures private.

## Release 80-race desktop rechecks

The release executable with SHA-256
`8496e96853ca5ab97ddc93838920149037ea88f9096953df023e82f467a03e25`
completed the native desktop routes `season79-single/single-new` and
`season87-three/local-3`. They used separate private X11 displays.
Both used scripted keyboard input and a disposable profile. The
independent log check under `analysis/raw/mcr15/validation91/` verified
all 80 course launches and 640 ordered result rows for each route
against its native journal.

| Native route | Window samples | Profile | Ending |
| --- | ---: | --- | --- |
| solo Easy | 31,486 | Seven matching promotion saves, latest retained at return | Winning film returned to the menu after all 2,079 frames, zero reported drops |
| three-player Medium | 41,265 | Save blocks unchanged across all eight profile records | Charlie's final elimination returned to the menu without playback |

Each process held one XID and one renderer address at every measured
handoff. Alpha and Bravo left after race 70. The next garage showed
active profile slot 2, then one Start launched course resource 35.
Each of the last ten races used one local turn. The native journal kept
Charlie on row 2 and profile slot 2.

### Owner-immunity release recheck

Release SHA-256
`2fc964bc5944427b4062e982391c50bbc3d8c44fcbad9a08743c7cbccdc577ec`
completed all 80 races on the corrected three-player Medium journal
`c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99`.
The desktop audit checked 640 ordered result rows, 220 menu starts and
88,742 window samples on the private X11 display. The driver binding
stayed on profile slot 2 after Alpha and Bravo left at the seventh
promotion. Charlie's final elimination returned to the frontend in
the same window with zero film frames and all eight save blocks
unchanged. The audit is private under
`analysis/raw/mcr15/candidate95/race69-owner-immunity-trial/release-desktop-three-audit.json`.

## Desktop replays of the pinned seasons

The next three `mcr.championship-season.desktop.v1` runs used the
[80-race journals](MCR-15-SEASONS.md#inputs-and-native-results) and
three separate Xvfb displays. Each release reached all 80 post-race
tables, retained SDL window 2 and XID `0x40003a`, and returned to the
menu. The local victory dismissed Bravo's notice. The local defeat
dismissed Alpha's notice, then Bravo's. Playback counts include
skipped presentations. Drops under load were substantial on the two
winning runs. See the [terminal comparisons](MCR-15-ENDING.md#local-winner-after-eighty-races)
for the independent original recordings.

| Run | Release executable SHA-256 | Ending frames | Dropped |
| --- | --- | ---: | ---: |
| season25-single | `38529453326a3bf8a4d83300eed963d2e1841ed66b9c20db5cd9e5e87f09ed79` | 2079 | 72 |
| season25-local | `c8f5b05e33944db94c60f3e9774157cef2a2c6ad9d1ff9985c38cb2c31f3403e` | 2079 | 203 |
| season25-out | `3976c25daad98d39e4461d0d8bddf18d3882fd8e4314f0dcdf99c206abac81e9` | 0 | 0 |

On release `611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d`,
`season40-single` and `season40-out` repeated the corresponding v1
routes. The solo replay reported one drop. Neither the `season40-local`
timeout while waiting for Results nor the `season43-local` image
write failure after race 66 counts as a completed test.

The solo replay `season46-single` on the same release completed
`mcr.championship-season.desktop.v2`. It verified all 80 settlements
and seven promotions while recording each menu before Start. SDL window
2 retained XID `0x40003a` through the race handoffs and ending. The film
clock accounted for 2079 frames, of which nine were dropped. The
frontend returned after playback. The original screenshot comparison
is a separate check of the recorded panels and race frames.

The two-seat defeat replay `season46-out` completed the same v2
verification. It checked all 80 settlements and kept the same X11
window through the two dismissal notices and frontend return. The
ending player was never started. Its original screenshot comparison
is separate from this session and window check.

The two-seat winning replay `season46-local` also verified 80
settlements in one window, dismissed the eliminated driver, played
the film and returned to the frontend. Its playback clock accounted
for 2079 frames with 12 dropped.

## Release without diagnostic switches

The v2 desktop replays `season53-three53/local-3` on Medium and
`season53-four49/local-4` on Easy each completed all 80 races on
release SHA-256 `611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d`.
Both checked seven promotions and returned to the frontend after
dismissing every local driver in profile order. The three-seat run
dismissed Alpha, Bravo and Charlie. The four-seat run also dismissed
Delta. Both retained SDL window 2 and XID `0x40003a` throughout the
run and never started the ending film. Their journals and original
comparison limits are recorded in [season evidence](MCR-15-SEASONS.md).

On 2026-12-14, the Linux x86-64 release
`611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d`
started from an unrelated working directory via a local wrapper that
changes to the repository and executes `mini-car-racing` with no
arguments. Neither the launcher nor the child received any `MCR_*`
variables. The environment used a private home and XDG directories,
a fresh Xvfb display, Mesa software rendering and dummy audio. An
external monitor sampled mapped root windows. All 3905 samples had the
single expected XID `0x40003a` within their respective processes.

| Private run | Entry and selection | Observed course resources | X11 samples | Exit |
| --- | --- | --- | ---: | ---: |
| stock48-new | First run with no file, name editor, controls, New, Medium, initial purchase | 0 and 1 | 1294 | 0 |
| stock48-load | Load an [earned Easy promotion](MCR-15-SEASONS.md#inputs-and-native-results) at H | 35 and 36 | 1047 | 0 |
| stock48-local | Four configured local players, Medium, each buys a car and presses Start | 0 and 1 | 1564 | 0 |

The same executable and launcher passed three additional ordinary-menu tests
with one, two and three local seats (`stock55-1`, `stock55-2` and
`stock55-3`). The external monitor recorded 1284, 1440 and 1562 samples,
respectively. Each sample contained only XID `0x40003a` in its own private
display. Each process reached Results, Rating and a second race, then exited
with status 0 after a window close request. All three local profile files
were byte-identical to their inputs after shutdown.

Each route used ordinary XTEST clicks and keystrokes. After skipping
the intro, selecting the route and entering the race, we held Up for
1250 ms. Escape, Return, Escape, Up and Return exercised pause, resume
and cancellation. Results and Rating led to the next set of game menus.
Pressing Start for all active seats launched the second race. The
compositor close request during its Pause dialog ended the process
successfully. The local and load profiles were byte-identical before
and after, with SHA-256 `4cddaa7d0841e5384149766c81874be9e24ce701182b83c4e5863c67bccd08f1`
and `e79d6038103bf023e49e2979833b0c45ec75ce3310fb636b267ce0aaa6d9a472`
respectively. The fresh route created its own 6740-byte profile.
This test checks ordinary startup, transitions and shutdown. See
[local driving](MCR-15-LOCAL.md#local-opening-matrix) for independent
controls and [window evidence](MCR-15-WINDOW-LIFECYCLE.md) for compositor
identity on two virtual outputs.
