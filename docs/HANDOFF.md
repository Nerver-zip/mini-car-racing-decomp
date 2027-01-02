---
title: "Project handoff"
summary: "Launcher and playable modes, evidence limits, local verification and Championship integration."
category: handoff
status: current
tags:
  - handoff
  - current-state
  - agents
---

# Project handoff

`dev` is the integration branch. It holds `main` at 0.4.0 and the merged PRs #62, #65 and #67,
which the next three chapters describe. Nothing of it is released yet.

**Glacial and volcanic circuits** are on `feat/glacial-volcanic-circuits`, in a Draft against `dev`
([PR #69](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/69)). Ten circuits for two
leagues of a new championship: 01–05 on snow and 06–10 on volcanic ground, six of them at night.
They follow the league courses of the original and add no rule. Until the championship exists they
are played as solo Time Trials. Their sources are in
[`tools/elements`](../tools/elements/course.hpp) and the guide is
[GLACIAL-VOLCANIC-CIRCUITS.md](GLACIAL-VOLCANIC-CIRCUITS.md). Build them with the targets
`glacial-trials` and `volcanic-trials`, start them with
[`tools/elements/trial.sh`](../tools/elements/trial.sh), and check them with `glacial-trials-check`
and `volcanic-trials-check`. [`tools/elements/pace.py`](../tools/elements/pace.py) compares their
pace with the league courses. The game itself changes in one place: `--versus-nitro` gives the
player Nitro in a race against the CPU, for tests. Open:

- Nobody has driven the circuits by hand. That is the next step, and it is the owner's.
- The brief asked for a review score of 8.5. Two blind reviews gave the ten a mean of 6.1 and 6.6,
  and the league courses of the original 5.8 and 6.2. The owner decides whether the target stays.
- On 05 the three fastest cars land past the end of the slope and hop once more.
- The championship and its menus are still to be made. The start has room for twelve cars while the
  game starts eight. Windows is untested.

**Weapon and explosion lights** are in `dev`
([PR #67](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/67)). On the night circuits, shots, hits, mines, car explosions and nitro light the road, the
walls and the cars ([`effect_lights.cpp`](../src/app/race/hd/effect_lights.cpp), described in
[DYNAMIC-LIGHTING.md](DYNAMIC-LIGHTING.md#weapon-and-explosion-lights)). A car explosion burns as
long as its fireball and walls stop it. The race simulation, Classic, daytime courses and
`--no-lighting` are unchanged: race logs and pictures are identical to #65. The menus offer these
circuits for Time Trial only, so players do not see weapon lights yet. Until the owner decides on
Versus at night, try them with `--versus-cpu`, `--versus-weapons` and `--versus-rear`. Open: draw
times on a graphics card and on Windows, and weapon lights on low quality with a full grid, where
the lamps of the cars take every place.

**Dynamic nighttime lighting and vehicle headlights** are in `dev`
([PR #65](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/65)).
Enhanced mode now loads per-track `.lighting.json` and half-resolution `MCRGBUF1` surface
G-buffers (`src/hd/lighting.cpp`, `src/hd/gl/shaders.hpp`, `src/app/race/hd/world.cpp`,
`src/app/race/hd/models.cpp`) to render real-time environmental lighting on 3D vehicle bodywork,
functional dual headlights/taillights for all 8 vehicle models (human and CPU), explosion blast
flashes and respawn lifecycle handling, map-shadow illumination, layer-safe overpass isolation,
and heightfield wall occlusion. All five After Dark circuits (`classic06`–`classic10` in
[`tools/classic/night.cpp`](../tools/classic/night.cpp)) are adapted with darker nocturnal
palettes and unlit sections/underpasses. They are baked bright enough to drive with the lighting
off, and dimmed by it (`ground_exposure`). They export `.lighting.json` and `.gbuf` via Track
Studio, and pass `mcr_classic check` + `tools/classic/check.cmake` for all 8 car models with 0 crashes,
0.0 s wall/air/hops, and 0 overpass issues. Track Studio courses bring no CPU links, so
`src/simulation/opponent_course_navigation.cpp` makes them from the distance left (original
courses are untouched), and `--versus-cpu 1-7` races on them. The Time Trial ghost has no lamps
and takes no light on purpose. Classic mode (640x480) and daytime/original courses are unchanged
(byte-identical to #62 on A1 in Classic and Enhanced). All five circuits were rendered on a
GTX 1060 (Linux, driver 580); frame timings there and Windows remain unverified; see
[DYNAMIC-LIGHTING.md](DYNAMIC-LIGHTING.md) for architecture, Track Author Guide, and benchmarks.
The skills `track-circuit-design`, `track-terrain-dressing` and `track-quality-audit` cover new
circuits, with [night lighting](../.agents/skills/track-terrain-dressing/references/NIGHT-LIGHTING.md)
and a CPU race over every jump.

**Classic circuits** are a solo preview in `dev`
([PR #62](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/62)).
Build on Linux with `cmake --preset release` and
`cmake --build --preset release --target mcr_race_viewer classic-trials -j1`.
Run [`tools/classic/trial.sh --classic`](../tools/classic/trial.sh) to choose from 01–05
or add `02` for Red Mesa. The selector uses the local Asphalt Duell DAT and EXE or reads both from
`MCR_DISC`. Compact circuits (`01`, `05`, `07`) run two laps and long circuits (`02`, `03`, `04`,
`06`, `08`, `09`, `10`) run one lap so every Time Trial finishes inside the 30–73 s pace window.
Drive with the arrows or WASD. R retries, Esc switches tracks and Q quits the selector. The viewer
loads a custom course without opening a profile, keeps the same projection for the minimap route
and car dot, and reserves a band below the lap counter for the map. Both `classic-trials` and
`classic-night-trials` sync `.ppm`, `.json` and `.rgb565` alongside `.course` in `out/trials/`.

The five [daytime layouts](../tools/classic/circuits.cpp) have their own catalogue. Red Mesa
keeps the drawn northeast start and replaces the loop with two viaducts, a canyon
descent and a climb with a 3-pad V-cluster booster (Three Viaducts and Sunset Basin also use
3-pad V-cluster boosters). Oil and glue cover a wider area on the road.
Track Studio ([`kit.cpp`](../tools/track_studio/kit.cpp), [`render.cpp`](../tools/track_studio/render.cpp))
provides `Scene::bounce_scale` for firmer lighting contrast, multi-plane faceted `boulder()`,
multi-tier ragged `pine()`, 16-rib fluted `cactus()`, `barrel_cactus()`, graphic `AdTheme`
`sponsor_hoarding()` and `billboard()` panels (with procedural emblems and clear sightlines),
`floodlight_tower()`, and bridge-safe `guide()` (suppressing roadside chevron posts on elevated
decks while preserving continuous centerline and edge markings). The
[daytime scenery](../tools/classic/scenery.cpp) uses multi-scale terrain/asphalt bump, weathered
steel/timber guard-rails, classic red-and-white kerbs, real-scale trees/cacti/palms, graphic
fictional motorsport advertising, a terraced alpine lodge on Fir Hollow, expanded `Land::lay`
margins, and no people or animals.

After editing a layout, run `cmake --build --preset release --target classic-trials-check -j1`
with the local DAT. This checks [spill contact](../tools/classic/check_spills.cpp),
clean driving and recovery. All five daytime circuits pass for all eight car models with 0 crashes,
0.0 s at walls, 0.0 s air/hops, and 0 overpass bleed-throughs. Overlapping spill contacts can still
request a sound more than once, and a simultaneous twelve-car start remains untested.
Keep championship integration separate from this preview.

**After Dark** adds five original circuits to the same selector at 06–10. Build their
courses with `cmake --build --preset release --target classic-night-trials -j1`.
Run `tools/classic/trial.sh --night` for the night picker or add `07` for Tidal Gates. The
[course sources](../tools/classic/night.cpp) define the road profiles, three rows
of four grid reservations, front-right moonlit lighting, start gantries/signal towers with
flanking high-mast floodlights, graphic illuminated billboards/hoardings, road lamps
(`2.35–2.75 u` apart, with planned dark stretches), viaduct parapet lamps, and world-coherent
nocturnal lighting (22–47 exported lights per circuit). Cable Pass climbs to a summit with lit cable-car pylons, aviation beacons, suspended
gondola, and hillside chalets before five downhill turns and a 3-pad booster. Tidal Gates divides
around a natural harbor basin with a flat reflective water plane, shore foam, floodlit north dock
crane/containers, red/green navigation buoys, moored lit workboats reflecting on the bay, and
painted fork gore chevrons. Knotwork and Timber Crest each cross three lower roads
(`longest_hidden <= 0.93 s` and `<= 0.91 s` respectively across all eight cars) with illuminated
viaduct decks; Knotwork places a floodlit quarry pump-house, beacon-topped silos, and truck in the
central bowl and Timber Crest places a floodlit timber sawmill and lit forest cabins among tall
pines. Cutter Yard carries its northern shelf on a multi-pier viaduct with continuous lane lines
and deck lamps, pairing a rough gravel dogleg shortcut (paved under the bridge so occlusion stays
`<= 0.93 s`) with a boosted outer route that beats the shortcut on all eight cars by 3.25–5.03 s,
beside a floodlit freight rail siding with a shunter locomotive and red/green railway signal. Use
`classic-night-trials-check` for the all-model driving and recovery sweep against the local DAT;
all five After Dark circuits pass with 0 crashes, 0.0 s wall/air/hops, and 0 overpass issues.

**MCRE-05 (World Tour)** is released with 0.4.0-beta.5. The Championship Tour of the 0.4.0 betas has become a
campaign of its own: eight leagues of five worlds, a goal for each world, progress that is never
lost, and its own money. It shares the race with the Championship and nothing above it. Read the
[player guide](WORLD-TOUR.md), the [decisions](decisions/0009-WORLD-TOUR.md) and the
[report](MCRE-05-REPORT.md). Leagues, goals, opponents and rewards are one table in
`src/app/world_tour/content.cpp`. After changing it, run `world-tour-*` and the
[balance lab](../analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md). The feature key, the asset package and
the statistics modes keep their old names, since players' files refer to them. The pictures are an
[asset package](../formats/ASSET-PACKAGES.md) with a release of its own
([RELEASING.md](RELEASING.md#asset-packages)). New maps, cars and skins are meant to follow the same way.

**MCRE-06 (Off the Road)** adds 21 new tracks to the Time Trial of Enhanced, all of them computed by
`tools/track_studio`. The owner has driven them, also in high definition, and approved them for
0.4.0-beta.6 on 2026-12-27. They come as two optional [asset packages](../formats/ASSET-PACKAGES.md), the
tracks (84 MB) and their pictures in high definition (330 MB), which the launcher downloads when asked.
Both are too large for git: `packaging/computed` holds their manifests, and
[RELEASING.md](RELEASING.md#computed-packages) says how to publish one. Read the
[guide and catalogue](EXPERIMENTAL-LEAGUE.md), the [decisions](decisions/0010-EXPERIMENTAL-LEAGUE.md) and
the [report](MCRE-06-REPORT.md).

**Two menus changed with it.** The launcher groups the Enhanced features under *Custom modes*, *Enhanced
graphics* and *Gamepad support*, each with one main switch
([player guide](ENHANCED.md#the-original-game-with-a-better-picture)). While World Tour is on, Single
Player asks for the mode first and then shows what it offers
([decision](decisions/0009-WORLD-TOUR.md#the-way-in-single-player)). Classic, and Enhanced without
World Tour, keep the original's screen. Open when this was written: the Docker end-to-end suites of the
launcher with both changes, which must pass before the tag of 0.4.0-beta.6.

**Two release checks and a message** are released with 0.4.0-beta.4. Cars were not darkened in shade with
*Enhanced texture filtering*; the shader is fixed ([car shade](../analysis/evidence/CAR-SHADE.md)).
The booster jump of the first Moon race, which turns the car over and can cost a
checkpoint, is the same in the original and was left alone
([Moon jump](../analysis/evidence/MOON-JUMP-PROGRESS.md)). Instead, Enhanced now tells a
driver who has missed a checkpoint: *Illegal Shortcut! Go Back!*, on every course and in
every mode with checkpoints, behind the feature `shortcut-warning`
([rule and checks](SHORTCUT-WARNING.md)). It only reads the race.

**MCRE-04 (Driver Statistics)** is released as a beta.
*Stats* in the Enhanced main menu shows the career and personal bests of every
driver, in all modes and over the LAN. A race is only read, once for each confirmed tick, and no
rule reads what is counted. Feature `driver-stats`, file `DriverStats.json`. Read the
[player guide](DRIVER-STATISTICS.md), the [definition of every number](DRIVER-STATISTICS-REFERENCE.md),
the [decisions](decisions/0008-DRIVER-STATISTICS.md) and the [report](MCRE-04-REPORT.md).
A new number needs a field, a line in its table, a rule in `DriverRecorder` and a line in the
reference, and raises the version of the file.

**MCRE-02** ([PR #39](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/39),
released as `v0.4.0-beta.3`)
adds high resolution rendering, widescreen, enhanced artwork and texture
filtering to Enhanced, for races and menus. The player's computer makes the
artwork from the player's own files (`--art`, launcher page *Graphics*). Classic
frames are byte-identical to the build before it. Start with the
[plan and coverage matrix](MCRE-02-PLAN.md), then the
[validation report](MCRE-02-REPORT.md) and the [player guide](GRAPHICS.md).
**Compare with the original in Classic at 640x480 only** (`AGENTS.md`). Open
items: Enhanced pictures on native Windows, and drawing them on graphics cards other
than an Intel Iris Xe. The state oracle is
certified (148 of 148) with the recordings made on 2026-12-22 in
`analysis/raw/qa-harness/recapture-mcre02`, which the default root now uses.
The game's `src/hd` builds
without a display; its race and menu parts are in `src/app/race/hd` and
`src/app/frontend/hd`.

**MCRE-01** adds optional gamepads, analog driving and vibration for 0.4.0
(PR #34, tagged `v0.4.0-beta.1`). Classic is the default and uses the
pre-Enhanced `v0.3.0` save location. Enhanced has separate progress by default
and can share the Classic save by explicit choice. For `v0.4.0-beta.2`,
circuit **Lapping Bonus** (`FUN_004201b0`, `FUN_0040eb50`, `FUN_0043d5a0`) now
skips retired opponents without latching `pair_max`, tracks the 180-tick timer
and combo (pausing while inactive), plays positional sound `422` (fixing
event-1 Attack Bonus to silent in `FUN_0040eb50`), and displays `DAT 237` in
single-view and split-screen modes; see
[CHAMPIONSHIP-LAPPING-BONUS.md](../analysis/evidence/CHAMPIONSHIP-LAPPING-BONUS.md).
The in-race **3D indicator arrow** (`FUN_00438800..FUN_00439090`) is now
unified across Time Trial, Solo Fun, Versus, 1P Championship (including
surviving non-zero seats), split-screen, and LAN using exact `0x3fc90fda`,
subject paint RGB565 color, viewport-local bounds, 120 Hz alpha decay, and
pre-HUD compositing (22/22 Unicorn x86 poses, 0 mismatches); see
[INDICATOR-ARROW-FIDELITY.md](../analysis/evidence/INDICATOR-ARROW-FIDELITY.md). LAN [protocol 4](../formats/NATIVE-LAN.md)
carries quantized analog commands and refuses another game version at
Hello. Its races use one arithmetic on Intel, AMD and ARM64, the host's clock
runs on its own thread and fills in missing commands, and a guest that is cut
off predicts for up to two seconds
([measurements](../analysis/evidence/LAN-PORTABILITY.md)). Races between an
Intel and an AMD computer agree tick by tick with either one hosting. Shortcuts,
checkpoints, laps and "Wrong Way" follow the original's instructions on all courses
([rules and case matrix](../analysis/evidence/ROUTE-PROGRESS.md)). The 0.3.0 launcher updates to 0.4.0 by itself; launcher 0.4.0 restores
the feature list that the 0.3.0 installer drops. Release notes are generated
from the history by `packaging/release-notes.py`, and the signed feed links
each offer to its GitHub release page (*What's new*). See the
[validation report](MCRE-01-REPORT.md), [player guide](ENHANCED.md),
[feature architecture](decisions/0005-ENHANCED.md) and
[driving measurements](../analysis/evidence/MCRE-01-DRIVING.md). Open items
before the 0.4.0 tag: native Windows checks, the release-time update
check from the real 0.3.0 download on the experimental channel
([RELEASING.md](RELEASING.md#updates-from-the-previous-release)), and the
original-replay LAN comparison since protocol 3, which needs a verified
original paired capture that this checkout lacks. The capture runner also
needs the disc image mounted read-only at `/mnt/asphalt`, which takes root
on this host.

**The first public release, 0.3.0, is published** (2026-12-19) and the
repository is public. [RELEASING.md](RELEASING.md) is the
procedure for the next one: a version tag makes
[release.yml](../.github/workflows/release.yml) build the downloads and draft
the GitHub release; the owner publishes it, signs the update feed locally with
`packaging/update-feed.py`, and
[update-feed.yml](../.github/workflows/update-feed.yml) serves it on GitHub
Pages. No workflow holds a signing key. The game and the launcher share one
version, set in `CMakeLists.txt`, with its notes in
[CHANGELOG.md](../CHANGELOG.md).

**MCR-19 (launcher, installation and updates) is merged
([PR #31](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/31)).**
A setup program for Windows and Linux copies the player's two original files
from a disc, an ISO image or a folder into the installation and no longer needs
the source. The launcher starts the
game, changes the picture settings, repairs, installs signed updates, replaces
itself and returns to the previous version when a new one fails. Read the
[launcher guide](LAUNCHER.md), [ADR-0004](decisions/0004-LAUNCHER.md) and the
[MCR-19 report](MCR-19-LAUNCHER-REPORT.md), which separates what ran on native
Linux, under Wine and on native Windows (reported by the owner on 2026-12-19,
with a Windows-Linux LAN race). The simulation did not change.

**MCR-18 (desktop packages and Windows–Linux LAN) is merged (PR #30).**
The simulation no longer calls the C library for transcendental functions:
[deterministic math](../include/mcr/simulation/deterministic_math.hpp) makes
Linux and Windows builds agree bit for bit
([determinism note](../analysis/evidence/MCR-18-DETERMINISM.md), deviation
D-54). Offline play still runs the original's x87 instructions on x86. The
certification suite passed 148 of 148 cases with `certified=true`. The
[MCR-18 report](MCR-18-DESKTOP-REPORT.md) lists what ran where; its portable
packages are replaced by the MCR-19 downloads. Open item: an Android device. Test runs must never reach the host's sound server. Two Wine peers
need separate prefixes (`docs/QA-HARNESS.md`, Windows peers under Wine).

**MCR-17 (car graphics parity) is merged (PR #29).** All three
Options levels now draw as in the original. Outside the Time Trial,
Normal uses a one-sample grid with unclipped placement and direct
writes. The Time Trial still draws Normal as Good. Projectile meshes
and shadows are drawn at Excellent instead of a white marker. The level
is one `SampleGrid` (`include/mcr/render/sample_grid.hpp`). Compared
Championship (one, two and four views), Versus crash and Fun Missile
frames have no differing pixel at any level. See the
[car graphics evidence](../analysis/evidence/FRONTEND-CAR-GRAPHICS.md#native-results-mcr-17).
The setting is local and cosmetic, outside the simulation and the LAN
protocol. Open item: a layered course outside the Time Trial at Normal.

**MCR-16 was validated by the owner on 2026-12-16 (PR #28).** The
[paired reference](../analysis/evidence/MCR-16-NETWORK.md) covers
lobby roles, Versus, timed and scored Fun matches and Championship
leagues, including [elimination](../analysis/evidence/MCR-16-NETWORK.md#one-peer-qualifies).
Run the [paired harness](QA-HARNESS.md#paired-original-lan-observations)
only in the authorized, isolated environment. The [portable session](../include/mcr/lan/session.hpp)
and [wire format](../formats/NATIVE-LAN.md) have headless coverage in
`lan-session`, `lan-protocol` and `lan-championship`. The
[LAN endpoint](../src/platform/lan_endpoint.cpp) and native lobby drive
real sockets. Linux games support Versus, the three human-only Fun
modes and Championship. The [LAN report](MCR-16-LAN-REPORT.md) covers
real-keyboard driving, three processes on private loopback, two
namespaces on a virtual LAN, failure recovery, Championship campaigns
and original comparisons. An eliminated host ends the league after its
Overall Rating and every guest shows Game Over, which each peer leaves
on its own OK. The original host closes before Results instead and
leaves a qualified guest blocked in a barrier for good
([D-51](DEVIATIONS.md)). Versus, Deathmatch and Championship also
passed between [two physical machines](MCR-16-LAN-REPORT.md#two-physical-machines)
on Wi-Fi. Open item: other platforms. The offline certification suite passed all 148 cases
with `certified=true` ([LAN report](MCR-16-LAN-REPORT.md#local-checks)). Keep the [delivery evidence](../analysis/evidence/MCR-16-NETWORK.md#per-seat-delivery)
separate from the earlier traces without per-driver command presence.
DirectPlay is used only for reference observations.

**Offline Championship is playable through the ending.** Start with
[release readiness](MCR-15-CHAMPIONSHIP-REPORT.md#release-readiness)
for the focus, profile and split-screen checks. [PR #27](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/27)
records the current candidate, its certification and remaining limits.

Five [80-race comparisons](MCR-15-CHAMPIONSHIP-REPORT.md#uninterrupted-campaigns)
cover four Easy campaigns and a three-player Medium loss. The
[native desktop seasons](../analysis/evidence/MCR-15-SMOKE.md#complete-native-desktop-seasons)
used recorded controls. Solo and two-player wins played the ending and
returned to the menu. The release menu loaded an earned Moon checkpoint.
The [three-player replay](../analysis/evidence/MCR-15-SMOKE.md#owner-immunity-release-recheck)
kept Charlie on profile slot 2 after two eliminations at race 70.
The [two-output checks](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md#two-virtual-wayland-outputs)
used private Sway displays. Physical placement and speaker output remain open.

The [opening comparisons](../analysis/evidence/MCR-15-ROSTER.md#recorded-and-live-controllers)
check live and recorded CPU commands separately at every difficulty.
[Two local promotions](../analysis/evidence/MCR-15-PROGRESSION.md#natural-local-promotions)
kept the correct seats into B, including Charlie alone on Hard.
[Original H replays](../analysis/evidence/MCR-15-MOON.md#ten-race-motion-comparisons)
from earned saves cover victory and defeat. See the
[paired results](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons)
for the shorter runs by roster and difficulty.

Read the [code map](ARCHITECTURE.md) for ownership and entry points,
[roadmap](ROADMAP.md) for scope and [comparison rules](COMPARISON.md) before
making a fidelity claim. The [earlier handoff notes](HANDOFF-HISTORY.md)
preserve previous milestones and historical test counts.

## What works today

| Route | Native behavior | Where to check the limits |
| --- | --- | --- |
| English frontend | Intro, drivers, bindings, options, mapped menu routes and local profile I/O. Use `--no-profile` for a disposable session. | [Routes](FRONTEND-STATE-GRAPH.md), [coverage](FRONTEND-TRANSITION-COVERAGE.md), [gaps](FRONTEND-GAPS.md) |
| Time Trial | In-process race, countdown, laps, pause, restart, cancellation and course records. | [Time Trial report](MCR-10-TIME-TRIAL-REPORT.md), [contact and recovery](../analysis/evidence/QA-STATE-ORACLE.md) |
| Versus | One human, zero to seven computers, three difficulties, equipment, awards, rating and rematches. | [CPU evidence](../analysis/evidence/MCR-14-CPU.md), [results and presentation](../analysis/evidence/MCR-14-RESULTS.md) |
| Championship | Single Player New and Load, local turns and simultaneous controls, CPU grid, results, promotion and terminal handling. | [Setup](../analysis/evidence/MCR-15-SETUP.md), [advancement](../analysis/evidence/MCR-15-PROGRESSION.md), [views](../analysis/evidence/MCR-15-VIEWS.md) |
| Fun | Solo Deathmatch, Capture the Flag and Keep the Flag on 11 selectable worlds. The ordinary setup creates no CPU opponents. | [Eligibility](../analysis/evidence/MCR-14-MODES.md#fun-modes-and-cpu-eligibility), [combat and equipment](../analysis/evidence/MCR-13-PARITY-MATRIX.md) |
| Linux LAN | Discovery, lobby, chat, shopping, Versus, three Fun modes and Championship between native peers, with rematches, elimination, departures and recovery. | [LAN report](MCR-16-LAN-REPORT.md), [protocol](../formats/NATIVE-LAN.md), [deviations D-48 to D-53](DEVIATIONS.md) |

Offline multi-human Versus and Fun
and general visual and audio equivalence remain open. Prepared QA
participants and poses are fixtures. Keep their results separate from
natural races.

The [same-seed comparisons](QA-HARNESS.md#same-seed-versus-comparisons)
exercise specific original and native scenarios, including the late
course 0 grid and rematch, a course 4 holdout, and the Hard course 9 Jumpjet
case. The [35-course sweeps](../analysis/evidence/MCR-14-CPU.md#audit-validation)
measure native completion. Reproducing CPU behavior also requires the same
roster, initial state, input schedule and RNG consumption order. Other
rosters and courses, long natural stalls and the full render and audio
paths still need individual comparisons.

## Where to start Championship

1. [RaceSession](../src/app/race_session.cpp) transfers the active campaign
   between the menus and race. [ChampionshipSession](../src/app/championship_session.cpp)
   binds cars and driver records to participant IDs. Grid slots and surviving
   local seats have separate maps.
2. [Circuit settlement](../src/simulation/race_driver.cpp) projects one award
   per participant. Check [accounting](../analysis/evidence/MCR-15-ACCOUNTING.md)
   and [qualification](../analysis/evidence/MCR-15-PROGRESSION.md) before changing
   the shared calculation. The [route test](../tests/championship/route_test.cpp)
   crosses seven promotions, reloads the profile and exercises elimination.
3. Compare [initial grids](../analysis/evidence/MCR-15-ROSTER.md) with
   `python3 -m analysis.qa_harness.championship_capture check easy`. Repeat
   for Medium and Hard. Report prepared promotion loads and
   [CPU shopping](../analysis/evidence/MCR-15-ROSTER.md#prepared-shopping-comparison)
   separately. The [coverage matrix](MCR-15-CHAMPIONSHIP-REPORT.md#coverage-matrix-v2)
   tracks full seasons, local seats, Moon trajectories and endings.

## Verify a change

From the repository root, run both presets before a commit, push or PR.
The [quick checks](ARCHITECTURE.md#focused-tests) help during editing.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_preservation_audit.py --check
```

- [CI](CI.md) runs on GitHub-hosted Linux (Ubuntu 26.04, Fedora 43) and
  Windows runners, builds both desktop packages and requires one arithmetic
  fingerprint and one race digest on every build, whatever the CPU vendor. Draft PRs skip remote CI.
- For covered simulation state, follow the [oracle procedure](QA-HARNESS.md#differential-state-oracle).
  Use verified local originals when only C++ changes. Recapture when the
  protocol, inputs or shim change. The [opponent handoff](QA-OPPONENT-READINESS.md)
  needs the [unfiltered suite](QA-HARNESS.md#run-a-comparison-suite) on
  the candidate commit with `certified=true`, including strict repeats.
- On a private display, run the [Fun tracks scenario](../analysis/qa_harness/scenarios/frontend-parity-fun-tracks.json)
  to check that cancelling a solo race shows results and overall rating
  before returning to the selector. The [Versus and Fun scenario](../analysis/qa_harness/scenarios/frontend-parity-versus-fun.json)
  checks that cancelling Versus shows the interrupted results and overall
  rating, then returns to the game menu where the selector can be reopened.
  Both use the [native scenario runner](../analysis/scripts/mcr-frontend-scenario.py).
- Preserve [capture directories and runner logs](QA-HARNESS.md#keep-the-capture-and-its-runner-logs)
  together. Reconfigure after restoring either. Report comparisons omitted
  for missing logs separately from CTest passes and skips.
  The historical `native-race-projection-local-capture`
  needs archived inputs beyond the current DAT. `msd-local-asset` runs in
  dev and is disabled in core.

## Canonical reference

Use [Asphalt Duell](decisions/0001-ASPHALT-DUELL-REFERENCE.md) only.
Keep local media, saves, captures and generated evidence in ignored paths.
The [workflow](WORKFLOW.md) covers the isolated runner, evidence and
[executable inventory](EXECUTABLE-INVENTORY.md).

| File | SHA-256 |
| --- | --- |
| `AsphaltDuell.exe` | `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` |
| `datfile.dat` | `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4` |
