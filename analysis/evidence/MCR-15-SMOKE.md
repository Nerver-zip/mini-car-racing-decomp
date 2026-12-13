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
