---
title: "MCRE-01 Enhanced and Classic validation"
summary: "How controller support, analog driving, haptics, saves and compatibility were tested against the released game and in the launcher."
category: tracking
status: current
tags:
  - enhanced
  - gamepads
  - launcher
  - report
---

# MCRE-01 Enhanced and Classic validation

The launcher can start either experience with the same installed game.
Classic is the default. Enhanced gets a separate set of drivers and records,
even when every feature is off. See the [player guide](ENHANCED.md) for
setup and [ADR-0005](decisions/0005-ENHANCED.md) for the contributor guide.

**What the comparisons show.** In [nine scenarios](#classic-checks),
Classic matched the released game on all 269 exported menu images,
24 fixed-tick race frames, 198 screen states, 175 sound requests and four
saves. The [CPU traces](#controls-and-simulation) matched across 24 pairs
of races. [Launcher checks](#launcher-and-progression) covered separate
saves, upgrades and rollback. [LAN protocol 3](#follow-up-analog-lan-save-choice-and-the-030-update)
carries quantized analog commands and refuses other game versions. Enhanced
can share the Classic save by explicit choice, and the 0.3.0 launcher
updates to 0.4.0 by itself. See
[the packaged build](#checks-on-the-packaged-build) for a repeat after
the launcher recovery changes.

**What remains unverified.** Missing historical isolation logs prevent
[original-state certification](#original-evidence-and-its-limits).
[Controller checks](#live-controller-checks) used SDL virtual devices.
The [platform checks](#packages-and-platforms) ran Windows programs under
Wine. No physical DualShock 3 was available to test trigger response or
motor feel. See the [reproduction commands](#reproducing-the-checks).

## Reference and scope

The baseline is the released [v0.3.0](https://github.com/Nerver-zip/mini-car-racing-decomp/tree/v0.3.0)
at `669267668e93618857a2764c653f1f6c5a318a58`. Implementation started on
`fe3580a8e9e6e05f45d27ceee497ce825c2f1e27`. The six local release archives
matched the release checksums. The Linux game used for comparison has SHA-256
`04ec81598fd992d501580065c4d6c047ae0ede015555ffa94c711109a3aec9c9`.

These comparisons test preservation of the native release. The
[canonical original](decisions/0001-ASPHALT-DUELL-REFERENCE.md) remains
the reference for historical fidelity. Gamepad navigation, analog inputs,
vibration and the separate save namespace are new features. The tests use
the original DAT and executable as local read-only resources. No new
original gameplay captures were made for these features.

The released tag and the starting revision differ only in documentation
and the published update feed. Neither contains Enhanced. Version 0.4.0
identifies the new source and packages during development.

## Controls and simulation

| Check | What it establishes |
| --- | --- |
| [Feature matrix](../tests/app/enhancements_test.cpp) | Two experiences × 16 requested subsets × 16 installed subsets. Stored choices survive Classic, absent prerequisites and unsupported features. |
| [Profile round trip](../tests/app/enhancements_test.cpp) | Two independent driver names, course records, Championship leagues, money, rosters, markers and complete save bytes survive switching with gamepads off. |
| [Digital controls](../tests/app/gamepad_drive_input_test.cpp) | All 512 direction, pedal and action combinations at full travel reproduce the digital commands, including opposing inputs, with each analog switch pair. |
| [Analog driving](../analysis/evidence/MCRE-01-DRIVING.md) | All eight stock models produce ordered responses at partial and full input. Full commands preserve the existing vehicle state digest. The checks include reverse, grip, off-road attenuation, the six-tick control poll, wheel poses and neutral yaw. |
| [CPU isolation](../tests/simulation/enhanced_player_input_test.cpp) | Twelve race pairs on plain ground and dirt match at initialization and 480 ticks, including a complete vibration pulse on dirt. A separate 180-tick run changes human input and checks a distant opponent. |
| [Device service](../tests/gamepad/sdl_gamepads_test.cpp) | SDL virtual axes, buttons, identical devices, stable live assignments, hot unplug, same-frame replacement and rumble callbacks. |
| [Feedback mixer](../tests/app/haptics_test.cpp) | Event onset, cooldown, motor mix, output strength, cancellation and silent states with no hardware. |

The analog adapter feeds the existing signed steering and throttle targets.
At 120 ticks, model 2 reached 0.499359 speed units with quarter throttle
and 2.016180 at full throttle. Its quarter-turn request changed yaw by
0.128207 radians relative to straight driving, compared with 0.535487 at
full input. Very small turns can move a car while the existing wheel byte
still rounds to center. No CPU code, vehicle tuning or integration rule
changed.

The independent resource verifier matched the pinned executable and DAT
hashes and checked all 104 vehicle meshes against the resource map. Both
inputs were mounted read-only for that check.

For a separate CPU comparison, I built the Championship probe from the
unmodified release tag and the candidate using the same Linux toolchain.
At each difficulty I ran eight courses with the same seed and generated
human controls. The streams matched byte for byte in all 24 pairs. Each
includes seven opponents from initialization through tick 1,200 and the
positions, velocities and progress of all eight cars from tick 0.
That is 201,936 opponent observations, 201,936 decisions and 230,592 car
samples per build. The SHA-256 of the concatenated streams in the command
order below, events then cars, was
`d525cf72b4eef92e04230d1440a5c7100d169fa6b9118771a68fa56e357cead5`.
This checks equivalent commands over a bounded run. A human driving a
different line can still change a race through ordinary interactions.

## Live controller checks

The [game harness](../analysis/qa_harness/enhanced_gamepad.py) drove
the packaged Linux game on private X11 displays in 11 cases. The cases
cover a bare Classic launch with Enhanced preferences, a new driver and
Time Trial, digital threshold hysteresis, each analog channel separately,
three and four local players, Championship, Versus, Fun and a prepared
results sequence. The case with the prepared results starts at a diagnostic
checkpoint. The other cases enter through the normal frontend.

- The steering-only case recorded −0.715935 steering with full forward
  and reverse commands. The pedals-only case recorded −1 steering and
  0.715909 forward or −0.715935 reverse. Both used the right stick with
  inversion and remapped confirm, cancel and pause. The replaced controls
  stayed silent.
- Losing focus cleared the commands. Releasing just the stick restored
  steering while the held trigger stayed suppressed. Removing and replacing
  a controller left the other driver's input intact. The mixed three-player
  case recorded both gamepads' motor callbacks, including 21 nonzero pulses
  matched to the affected cars in this run. A separate digital case with
  vibration off recorded none.
- The Championship case used the second driver, bought equipment, entered
  the race and returned through results. Cancellation in the opening
  league preserved the existing saved Championship data. Promotion is
  covered by the portable progression tests.

The first four-pad check allowed a stationary or destroyed car to satisfy
an input check. Moving the pedals into the countdown caused false starts.
The strengthened case starts with one selected driver. Players 4, 3 and 2
pick their drivers with their own controllers. Each player then chooses a
car. The test waits for green before pressing the pedals and requires all
four drivers to be alive and moving on the same poll. The following samples
came from tick 432. Four identical virtual controllers were assigned in
local seat order to profile slots 2, 0, 3 and 1.

| Player | Steering | Signed throttle | Action mask | Speed | Health |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | −0.715909 | 0.479151 | 1 | 0.920110 | 60 |
| 2 | −0.431818 | −0.479151 | 2 | 0.352581 | 54 |
| 3 | 0.431836 | 0.479151 | 4 | 0.890753 | 59 |
| 4 | 0.715935 | −0.479151 | 8 | 0.788536 | 55 |

No CPU row received a pad. Player 4 paused, players 3 and 2 advanced the
results, and player 1 had to release and press the shared fire and confirm
button again to leave. The final profile contained the four selected slots
in order. Exact event ticks depend on input and display timing.

The packaged rerun reached the same four commands and action masks at
tick 396. All four drivers still had 60 health. Their speeds in seat order
were 0.545610, 0.335691, 0.225237 and 0.113421. Two packaged runs of the
mixed case recorded 30 and 23 nonzero vibration callbacks. In those runs
and two earlier ones (54 and 21 callbacks), the SDL output matched the
sequence of requested controller numbers and low and high motor levels
exactly. The test now compares the complete ordered sequences. It catches
missing and duplicate effects without assuming a fixed pulse count. A
fresh run with this stricter check matched all 31 callbacks.

## Classic checks

The [comparison tool](../analysis/qa_harness/classic_regression.py) verifies
scenario metadata, the successful-run marker and every named UI capture.
It compares all changes to logged screen state, every sound request in
order, input schedules and entire profile files. Consecutive identical
screen redraws collapse to one state. It reports differing UI frames by
name and fails on any differing fixed-tick race frame. With
`--strict-menus`, any change in a menu bitmap exported by the game also
fails the comparison. The tool reports live X11 grabs separately. Their
sampling time can vary even with a fixed input script.

The first seven runs used the release's normal animation timing. They
matched on 174 screen states, 149 sound requests and three complete profile
files. The first Enhanced-capable build compared here ran in Classic.
223 of 268 UI frame hashes matched. Repeating the release against itself
gave 221 of 268. Forty-four of the 45 differing candidate frames also
differed on the release repeat. The remaining `tab.bmp` difference was
194 pixels inside a 20 × 22 rectangle at the pause pointer. The race
dialog uses a wall-clock pointer animation. Counts alone cannot establish
pixel parity for those frames.

Adding repeated Time Trial races and ghost playback brought the comparison
to nine scenarios. Both builds matched on 198 screen states, 175 sound
requests, four profile files and 24 fixed-tick race frames. With the first
attempt at fixing preview angles, 289 of 324 named bitmaps matched. Of the
35 differences, 34 were live screenshots. The remaining image showed
vehicle 1 in the Time Trial selector. That scenario specifies angles for
vehicles 0 and 2. The runner now preserves those angles and supplies the
missing ones when `--fixed-previews` is requested.

With the corrected runner, Classic matched the release on all 269 exported
menu images and all 24 fixed-tick race frames. The 198 states, 175 sound
requests, four profile files and input schedules also matched. An independent
repeat of the release passed the same strict checks.

In both comparisons, 17 of the 55 live X11 screenshots matched. Of the
38 differences in Classic, 35 also differed on the release repeat. The
other three Classic images each matched a frame from a fresh v0.3.0 run
pixel for pixel. The live capture does not lock the display to a tick.

| Live image | Difference | What the release reproduced |
| --- | ---: | --- |
| Time Trial start | 1,401 pixels | The earlier release sample still showed the countdown. The Classic capture matched release tick 444, after the start. All 111 fixed-tick exports in the follow-up matched between builds. |
| Pressing Resume | 188 pixels in a 20 × 22 area | With the button held, 60 release samples contained 15 distinct pointer frames. Three matched the earlier release image and two matched Classic. |
| Course 0 finish attempt | 282,686 pixels | Both builds exported the same tick 480. The live Classic capture 26 ms later matched release tick 510. All 18 exports in a second comparison matched between builds. |

The evidence supports equality at the measured checkpoints. It does not
establish identical wall-clock presentation or input latency. An initial
sampling attempt timed out before the first redraw. The repeat passed at
the same timeout with its own data directory.

I also replayed all nine keyboard and pointer scripts in Enhanced with
an assigned SDL virtual controller left at rest. The game opened its own
user folder, and the runner verified that the pad stayed connected and
that no Classic save appeared. All 269 menu images, 24 fixed-tick frames,
198 states, 175 sounds and four saves matched v0.3.0. Of 55 live grabs,
15 matched. Two runs timed out waiting for the first frame and one timed
out in the X11 click helper while other jobs were running. Those runs
produced no success markers. The three repeats passed at the same limits.

The existing Versus script expected the course selector immediately after
cancellation. The released program showed the interrupted results, overall
rating and game menu. Both versions now follow those screens in the
[same scenario](../analysis/qa_harness/scenarios/frontend-parity-versus-fun.json).
The coverage tool exercises the portable race settlement at that boundary.

### Timing and pickup placement

I repeated the nine scenarios on the packaged build with Classic and
with an idle controller in Enhanced. Both passed the strict checks again.
Of the 55 live screenshots, 47 differed in Classic and 43 in Enhanced.
I investigated the six additional screenshot positions that had matched
in all the earlier runs.

Four were Time Trial starts. Both games had exported the same tick 480.
The live Classic images matched the release at tick 510 on courses 0, 5
and 10 and tick 540 when returning to 0 after the other courses. A denser
comparison covered eight ticks in each of eight races. All 64 exports
matched v0.3.0 for both Classic and Enhanced with an idle controller.

The other two were the Versus race and its pause screen. The differences
in Classic covered 183 and 91 pixels, respectively, at a money pickup.
My first follow-up sampled the same 425 ticks in all three programs.
Pickup placement still differed from the first tick. Both revisions
take a seed from the clock in [versus_seed](../src/app/frontend/race.cpp)
and use the state after roster generation for
[pickup placement](../include/mcr/simulation/fun_refill_world.hpp).
The earlier runs did not record those seeds.

The Versus scenario now fixes the seed at 10000. The runner also records
an inherited `MCR_QA_VERSUS_SEED` so the comparator rejects different
inputs. Both Classic and idle Enhanced matched every one of 425 exports
with seed 10000 and another 425 with seed 20000. All 425 frames also
matched between the two release runs. The comparator still rejected that
pair because the input seeds differed.

To make the placement visible, I chose two more seeds. At tick 1 in
v0.3.0, seed 10127 added one visible money pickup (181 pixels changed
from seed 10000) and seed 10063 added two (362 pixels). All 19 samples
for each seed differed from seed 10000. Both Classic and idle Enhanced
matched the release at all 38 checkpoints when given the same seed.

The live grabs after tick 720 caught the pickups at different angles.
Sampling ticks 720 through 810 in the release reproduced three of
the six images. The [pickup animation](../include/mcr/simulation/fun_rear_pool.hpp)
advances every five ticks and repeats after 30 frames. Sampling every
five ticks through 900 covered all 30 frames for each seed and reproduced
all six images. The release grabs matched tick 810 and Classic matched
tick 840. Idle Enhanced matched tick 780 with seed 10127 and tick 840
with seed 10063. The screenshots do not identify a unique tick.
Both candidate modes matched all 37 fixed exports per seed in the
longer check. All six new live images also matched a release frame.

In the complete Versus scenario at seed 10000, Classic and Enhanced
with an idle pad matched all 34 named images, including the live race
and pause screens, all 22 screen states and all 25 sound requests.
This run used the ordinary live screenshot timing.

## Original evidence and its limits

### Current CTest results

Both presets finished with **zero failures** in all three environments.

| Environment | Desktop | Core |
| --- | --- | --- |
| Local game data and surviving captures | 229 passed, 1 skipped | 216 passed, 1 skipped |
| Clean checkout with game data | 205 passed, 25 skipped | 192 passed, 25 skipped |
| Clean checkout without game data | 175 passed, 55 skipped | 165 passed, 52 skipped |

Core also disables the full intro decode. It passed on desktop with the
other 22 local asset tests, the ISO import, canonical appearance and
projectile rendering checks. The one skip with local captures needs
three archived MCR-08 projection files.

The [log inventory](QA-HARNESS.md#keep-the-capture-and-its-runner-logs)
identified 105 comparisons without runner evidence. Of these, 93 had
failed and 12 had skipped on other prerequisites. CMake now omits each
affected comparison until its files are restored and the preset is
configured again. None counts as a pass. All 18 runnable local oracle
comparisons still passed. Every retained test kept its previous outcome
in each environment. The new asset-free test covers the inventory.

I compared the test lists before and after using CTest's
`--show-only=json-v1`. In a temporary project, empty files restored the
registration of all 123 local oracle tests with unchanged commands,
working directories, skip codes and serial settings. Five comparisons
needed the CPU lap smoke log. Only the N1 repeat needed the second N1
display log. One Championship ledger comparison needed the tested menu
frame from its repeat.
The empty files were never used as evidence. The unit test confirms
that the strict reader rejects them.

The inventory maps 133 CTest capture directories, including repeats.
Adding the separate certification cases brings the total to 179.
The recorded paths match the first missing log in each of the 93 CTest
failures and 96 invalid certification cases. No historical logs were
reconstructed or copied from other runs.

### Before checking for runner logs at configure time

I repeated the builds in a separate checkout containing the tracked
candidate files and the same local game data, with no capture history.
Desktop passed 204 tests and skipped 130. Core passed 191, skipped 130
and disabled the full intro decode. Neither run had a failure. The
desktop run included all 23 local asset tests, the intro decode, ISO
import, canonical vehicle appearance and launcher window checks.
These numbers exclude unavailable historical comparisons from the passes.

I repeated both presets in that checkout with empty mounts over the
original and extracted data directories. Desktop passed 174 tests and
skipped 160. Core passed 164, skipped 157 and disabled the intro decode.
Neither run had a failure.

The two full CTest presets ran with local game data and the existing
capture directories. Desktop passed 228 tests and skipped 13. Core passed
215, skipped 13 and disabled the full intro decode, which passed on desktop.
**Both presets also reported 93 failures.** All 93 came from local
original comparisons trying to open missing display-isolation logs.
The DAT, executable, ISO, appearance and projectile rendering checks ran
successfully where enabled.

An earlier desktop run during two concurrent installer tests also failed
`lan-processes`. The first peer missed the six-second deadline to report
that it was listening. The same test passed in both clean builds and in
three consecutive desktop repeats without the installers. The complete
desktop preset ran again without those jobs. No timing limits changed.

I built the unmodified v0.3.0 tag and repeated every CTest case beginning
with `state-oracle-local-` against the same local evidence. The two
candidate presets and the release agreed case by case, including the
missing path for each failure. Of 123 cases, 18 passed, 12 skipped and
93 failed on 71 distinct missing logs. This reproduces the evidence gap
on the baseline. It does not establish a match in the affected races.

### Unfiltered original-state suite

The certification command groups cases differently from CTest.
The first unfiltered `mcr.oracle-suite.v1` certification run selected 148
cases. It passed 52, found no divergence in those cases and rejected 96
as invalid. **Certification is false.** Each rejection points to a missing
`smoke.log` under the local MCR-03 follow-up captures. Those logs attest
to the original run's display isolation. A new smoke test cannot establish
how an older capture ran. No evidence checks were relaxed.

Running the same suite against the unmodified v0.3.0 binaries built from
source gave the same case outcomes and measurements. The reports matched
after excluding elapsed time and the two producer binary hashes. All 96
invalid cases depend on 86 missing isolation logs.

| Scope | Policy and observations |
| --- | --- |
| `mcr.time-trial.post-update.v1` | 11 bounded, closed-loop comparisons across 24,608 ticks and 58 fields. The largest absolute error was 1.11 × 10⁻¹⁶ in `forward_x` on `c4_ramp_booster_jump`. |
| `mcr.time-trial.route.v1` | Three bounded route comparisons across 11,226 ticks and 65 fields. The largest absolute error was 4.92 × 10⁻¹⁹ in `lateral_accel` on the bridge round trip. |
| Strict original repeats | `left_turn` (720 ticks, 59 fields) and `c0_start_return` (588 ticks, 66 fields) matched bit for bit. Nine other repeat cases lacked valid evidence. |
| Other passes | 27 synthetic tests, strict upgrades, damage and allocator checks, and six prepared Championship checks. |

The bounded driving cases cover turns, braking and reverse, collisions,
ramps, bridges, surface changes, lap completion, bounce, drift and ice.
The route cases cover start and return, a full lap and a bridge crossing.
The incomplete matrix leaves gaps in the opponent, equipment, grid and
Championship comparisons. It cannot certify an opponent handoff.

## Launcher and progression

On private X11 desktops, the Linux and Windows installers each installed
the published v0.3.0 and then upgraded it to 0.4.0 without the original
disc. The Windows programs ran under Wine. Classic retained its two drivers
and a Championship in progress. Enhanced with gamepad support off created a
separate driver. Switching to the old game required choosing Classic.
Switching back restored the saved feature choices. Restoring an Enhanced
backup left Classic unchanged and vice versa. The checks compare the files
byte for byte. One Linux attempt timed out on the old installer's
destination page before the copy started. The full rerun passed, including
the cancellation of a partial copy, without changing the installer or
the test's timing limits. The same upgrade and profile checks passed
on a private Linux Wayland desktop at scale 2.

The signed update tests used two builds of the current source with
disposable signing keys and a local feed. The game versions 0.2.0 and
0.3.0 and launcher versions 0.1.0 and 0.2.0 here are test labels. The
upgrade above used the actual published packages.

- On Linux and Windows under Wine, the tests began with two distinct saves,
  two schema 1 markers with different line endings and Enhanced selected
  with analog steering off. The launcher resumed an interrupted download,
  updated itself first, switched the game and saved separate backups.
  The tests checked the bytes of both profiles and markers, including
  their backup copies, and compared every setting in the JSON file.
- Both desktops passed offline rollback, feed and package rejection, key
  rotation, failed first startup of the game and of the launcher, exclusion
  of updates while playing, moving the installation and repairing programs
  and data. The tests checked both saves again after recovery and repair.
- The first Windows run read the settings just after the pointer click
  while the captured screen still showed steering on. The runner now
  requires the visible switch to go from on to off before checking the
  settings file independently. The full rerun passed on the same binaries.
- An initial Linux interruption test stopped the signed update at 40 randomized
  times (seed 46447). Both original versions were still active 31 times,
  only the launcher had switched three times and both had switched six
  times. After every stop, the selected launcher reported its build, the
  game verified the installed data and both profiles and schema markers
  matched their starting bytes.
- A second Linux walkthrough stopped setup four times and the update
  eleven times. After each stop both sets of saved data and their markers
  were unchanged. Setup completed, the update resumed and the game opened.
  Reinstalling without the disc, damaging a private copy of the DAT and
  repairing it from the source also preserved both profiles.

### Recovery when the launcher and game update together

An early Windows interruption test exposed a problem with a paired
update. After two starts ended before the first window, the start program
correctly returned to launcher 0.1.0 and game 0.2.0. **Versions** then said
that the installation was current and offered the downloaded game 0.3.0
even though it needed launcher 0.2.0. The first regression tests reproduced
the unsafe selection and a backup taken before checking the requirement.
Setup could also select a dependent game too early.

The update planner now excludes failed launchers before choosing a game.
The launcher checks the minimum version at selection and Play, including
Classic. A setup upgrade records the pending game with its required
launcher, in either package order. The old game stays active until the
first window. A rollback cancels the pending change. A newer, immediately
compatible setup upgrade clears a superseded request.

The Linux and Windows tests published a signed local feed containing a
deliberately broken launcher and a game requiring it, both labelled 0.5.0.
Both programs answered the build-info probe. The launcher then failed
to open. The working launcher kept game 0.3.0 selected, explained the
requirement and disabled **Use 0.5.0**. The test checked both saves and
their markers, then launched the working game.

The packaged `paired-setup` test reproduced the premature game switch
on Linux before the fix. On the rebuilt Linux and Windows packages,
removing the new launcher before its first window returned the player to
the old pair. Neither profile changed and no backup was taken. Running
setup again without the disc repaired the launcher, made one backup
per profile with its original schema marker and opened the new game.

I then opened the previous launcher directly with Enhanced selected.
On Linux, **Play** was disabled but **Experience** still offered
**Use Classic**. That option helps when an older game lacks Enhanced
support. Here both experiences need a newer launcher. The final Linux
and Windows tests saw the same requirement on both pages, no offer
to switch experiences and no change to either save or the settings file.

One Windows run stopped after the fifth interruption. The game passed
its data check but the runner found no launcher window. A focused repeat
completed the update and showed two launcher processes at the same stop.
The runner used a matching process name to decide whether to reuse a
screen trace. In a controlled test, a child appearing during shutdown
left the runner reading an old screen. The revised runner stopped both
processes and requested a fresh start after every interruption. The first
run did not record process identities, so its exact cause is uncertain.

Both platforms completed the sequence, including the reinstall without
the disc and repair of the damaged copy. Each run interrupted setup four
times. On Linux the game was active after six update stops, then after
five on the repeat with the revised runner. On Windows under Wine the
fifth stop left the new launcher selected with the previous game still
active. The launcher confirmed its first window before the game switch.
After the sixth stop the new game opened. Both saves survived every stop.

After the recovery changes I repeated the randomized stops. Each stop
checked the selected versions and any pending switch, then ran the
selected launcher's build probe and the selected game's data check.
The new launcher could start with the old game while an update was
pending. The new game required the new launcher to have opened its
first window. Every pair was compatible and both profiles and their
schema markers were intact after every stop.

| Desktop | Seed | Old launcher and game | New launcher only | Both updated |
| --- | ---: | ---: | ---: | ---: |
| Linux | 39423 | 20 | 5 | 15 |
| Windows under Wine | 9989 | 20 | 13 | 7 |

### Display settings and save protection

In a separate Linux run the screen still showed the window-size row after
the test selected the whole monitor. The game reported borderless mode
with a 640 × 480 picture. The next click likely used coordinates from
before the layout change. The test now waits for each choice to show as
selected before finding the next one. On the same binaries the full-height
picture measured 1067 × 800 on the 1280 × 800 display. The windowed sizes,
whole-step scaling, damaged settings and missing-monitor fallback also
passed.

The [lifecycle test](../tests/launcher/launcher_lifecycle_test.cpp) also
exposed three unsafe recovery cases. The previous reader accepted the
numeric prefix of a malformed marker. A restore could treat an oversized
marker as absent. A linked backup folder could be listed under the other
experience. The game now accepts only a complete schema number. The launcher
stops if an existing file cannot be copied and ignores linked backup
folders. Within the same second it orders copies by numeric suffix so the
tenth copy follows the ninth. Each experience keeps its own ten backups.

The direct game command also rejects a Classic profile override pointing
to the Enhanced save. Before the first run a link to the user folder could
evade that check because the save did not exist yet. The comparison now
resolves the existing path prefix, handles Windows casing and still checks
existing files for hard links.

### Controller setup and navigation

The packaged launcher also detected two identical virtual pads, rejected
a duplicate assignment and persisted each player's choices. On Player 2
the test measured the change in the live steering preview after recentering
and inversion. Vibration at the selected strength reached only that pad
and stopped with gameplay vibration disabled. The test exercised capture
cancellation, a negative half-axis, reusing a previously held button, sharing
a binding, moving both conflicts and restoring defaults. A restart preserved
the assignments. A gamepad created a new driver in the installed game and
returned to the launcher without changing Classic.

In a separate test, unplugging a controller and connecting a replacement
while the launcher was hidden left the Play page unresponsive to the new
pad. The event loop was discarding the device notifications while the game
owned the display. It now releases the launcher's navigation handle during
play, asks the SDL backend to rediscover controllers on return and waits
for held navigation controls to be released. On the rerun the replacement
pad opened Experience. Holding confirm on exit did not restart the game.

The same controller then selected Enhanced and launched the installed
game. With only gamepad input, the player accepted a new driver's name,
entered a Time Trial, drove after the green light, paused, cancelled the
race and exited to the launcher. In this run at tick 516, the game logged
0.431836 steering, 0.479151 throttle and 0.157684 speed. Only Enhanced
progress changed. The packaged rerun observed the same values at tick
498. The test watches the game process directly because
the bootstrap program exits after starting the launcher.

At 200% text the tab bar originally filled the entire minimum window.
The tabs and content now scroll independently. With high contrast and
reduced motion on, the 560 × 420 window test could scroll to Configure
controllers and return to Experience. The test also checks the horizontal
bounds of buttons, choices, switches and sliders.

The launcher discovers the selected version's capabilities through the
[package manifest](../formats/LAUNCHER-PACKAGES.md). Installation compares it
with the packaged game's build information. The launcher preserves user
choices across a rollback and checks the selected profile's schema before
starting. The game alone interprets driver and Championship data. The
launcher handles whole-file backups and restoration. Version, repair, trial
startup and rollback tests live in [tests/launcher](../tests/launcher).

## Multiplayer and devices

The controller seat follows local selection order even if the profile
slot, grid row or surviving Championship roster changes. An unassigned
player can use the keyboard. Offline Versus and Fun retain the released
one-human limit. Local Championship and LAN allow multiple people.

*Historical (protocol 2).* The runs in the rest of this section used LAN
protocol 2, which carried nine digital bits per driver and thresholded the
controller online. They include a released v0.3.0 guest, which protocol 3
now refuses. [Protocol 3](#follow-up-analog-lan-save-choice-and-the-030-update)
replaces them for the current build. Vibration stays local in both.

In an early two-peer run under heavy compilation load the state journals
agreed for 2,180 ticks. The host missed the normal opening timing limits
at 89.61 Hz and 184.983 ms p95. The rerun without competing builds kept
the normal timing policy and used the same partial stick and trigger inputs.

| Linux loopback peers | Agreed ticks | Journal digest prefix | Opening Hz, host / guest | p95 ms, host / guest |
| --- | ---: | --- | --- | --- |
| Enhanced host, released v0.3.0 Classic guest | 1,644 | `270b17072bcfe14e` | 120.01 / 120.19 | 69.637 / 75.421 |
| Enhanced host with pad and keyboard, current Classic guest | 1,460 | `e0b1d643c796d35b` | 120.80 / 120.82 | 54.716 / 53.676 |

These checks covered discovery, joining, racing, two pauses, guest focus
loss, retirement, settlement and the return to the menu. The
[worker](../analysis/qa_harness/lan_windows.py) uses partial stick and
trigger travel on the first host seat, checks for steering, rejects any
fractional race input and checks the solo save area for all eight drivers.
Both runs used Linux game SHA-256
`32d226e765705ee1d3fc2dabfe1f2412daa7ff5d5280fbd38a16ee2295ebc036`.
Loopback timing does not predict latency across physical networks.

The final Linux game also ran the two pairings with Start on the host
controller opening the second pause. The host resumed the first pause with
the controller's confirm button after the guest had sent a chat message.
These runs used the same timing limits and the packaged binaries identified
below. The journals span both pauses through settlement. The opening
rates and 95th percentile input delays are measured before the first
pause.

| Enhanced Linux host with a virtual pad | Agreed ticks | Journal digest prefix | Opening Hz, host / guest | p95 ms, host / guest |
| --- | ---: | --- | --- | --- |
| One local driver and a v0.3.0 Linux guest | 1,400 | `2adab4f7c8fca908` | 120.83 / 121.01 | 50.055 / 47.548 |
| A second local driver on the keyboard and a current Linux guest | 1,392 | `becb8939e16c7567` | 120.68 / 120.57 | 54.150 / 41.296 |
| One local driver and a current Windows guest under Wine 11.23 | 1,432 | `26c1df5cabddbdbe` | 120.99 / 121.14 | 50.858 / 47.783 |
| Pad, keyboard, current Linux guest and five CPUs | 1,528 | `b021291aedc54ef0` | 120.28 / 120.28 | 77.284 / 72.648 |

In each run the client used Classic. The normal policy requires at least
110 Hz and p95 input delay at most 130 ms on both peers. The Windows run
used a private Wine prefix on a network-isolated virtual desktop. It also
checked that the display required its authorization cookie.

In the eight-car run, rows 3 through 7 belonged to CPUs. The host
controller drove only row 0. The same process then opened an offline
Time Trial with every network socket closed. The virtual stick and trigger
that had produced 1 and 1 in LAN produced 0.626599 steering and 0.709629
throttle at tick 498 while the car was moving. Neither peer needed a
preference change or a restart.

## Follow-up: analog LAN, save choice and the 0.3.0 update

Three increments on the same draft PR. Statements below are observed in the
named runs unless marked otherwise.

### Analog LAN (protocol 3)

[Protocol 3](../formats/NATIVE-LAN.md#commands) sends u8 flags and two
i16 axes in [-1024, 1024] per row. The sender resolves each local driver
with the offline code and that player's switches, quantizes with
`std::round(clamp(v) * 1024)` (non-finite becomes 0) and every peer applies
`value / 1024`, exact in binary32. Hello carries the game version, compared
before everything else. There is no fallback to protocol 2.

Asset-free coverage in CTest: the protocol fixtures (a 74-byte analog Input,
Hello with the version, every invalid flag, axis and retain combination, a
protocol 2 frame refused, Bye `version`), quantization (neutral, both
endpoints, 1/2048 rounding, NaN and infinities, all 2,049 levels round trip,
all 512 keyboard masks equal to protocol 2's controls), opposing pedals and
mixed keyboard and pad resolution, session and grid tests with analog rows
changing per window and a corrupted steering bit detected, championship and
Fun sessions, real-process peers with analog and keyboard drivers, and the
MCRJ1/MCRJ2 journal reader.

Real game, Linux loopback peers, release build SHA-256
`5a88885ebb4818089d8c212ba22e6b5b8742f2def86c3f4585425b8d0f11c31b`, virtual
SDL pad on host seat 1 with partial stick and trigger:

| Run | Result |
| --- | --- |
| Grid 2+1, host analog on | PASS, 1,400 ticks agreed, journal `3f260dfcff9b4a1b`; pad seat sent partial values in 1/1024 steps, keyboard seats exact endpoints |
| Grid 2+1, host analog off | PASS, 1,392 ticks agreed, journal `92823004820e3fb2`; pad seat sent exact endpoints |
| Join from game 0.4.1 (protocol 3) | Refused at Hello, guest back in the browser with "The other computer runs a different game version." |
| 0.3.0 guest browsing a 0.4.0 host | Listed, Join disabled, "Incompatible network version." (0.3.0 wording) |
| 0.4.0 guest browsing a 0.3.0 host | Listed, Join disabled, "Older game version (network 2)" |

| Grid 4+4 humans, host pad analog | PASS, 1,424 ticks agreed, journal `265658664b4248df` |
| Grid 2+1 with five CPUs, then offline Time Trial | PASS, 1,412 ticks agreed, journal `e4370dbe8ec67671`; offline after LAN: steering 0.626599, throttle 0.709629 at tick 498, identical to the protocol 2 build |
| Packaged Linux host with pad, packaged Windows guest under Wine 11.23 | PASS, 1,396 ticks agreed, journal `c035942dc972b730` |
| Recovery in the race, isolated LAN namespace: guest killed (1+2 seats), host leaves (2+1 seats) | PASS both; the survivor continues and the departing machine applies no results |

Journal prefixes are SHA-256 over the shared journal records, which every
peer must match record for record. Every PASS run met the normal opening
timing policy. The Wine run used the packaged Linux game
`07d715e7…` and Windows game `6a1c5c33…` from
`make-upgrade-releases.sh`, in a private namespace with no network, a
private Xvfb with an enforced cookie and no host audio. An earlier 4+4 run
under concurrent package compilation failed the timing limit (63.7 Hz, p95
200.6 ms) and is not counted. Wine is not native Windows; no native Windows
LAN run was made for protocol 3.

**Differential policy.** The offline input path, the simulation and the
CPU code did not change. The offline Time Trial after LAN reproduced the
protocol 2 build's values exactly, and keyboard commands are bit-identical
to protocol 2's controls (all 512 masks, CTest). The original-replay
comparison (`--case replay --reference`, `lan_differential`) feeds verified
original DirectPlay captures through `command_from_mask`; no verified
original paired capture is present in this checkout, so that comparison was
**not run and is unverified** for protocol 3. A new capture was attempted
on 2026-12-21: `lan_original` runs `run-mcr03-wine.sh`, which requires the
canonical image as a read-only ISO9660 mount at `/mnt/asphalt`; the mount
point was empty, and mounting the image (`udisksctl loop-setup -r`) was
refused without root, so no capture was made. The original game has no
analog LAN, so analog commands have no original reference; peer agreement
of shared state above is the check. The state oracle was not rerun because
no covered offline state changed.

### Classic saves in Enhanced

`--progress classic` (only with `--experience enhanced`) opens the Classic
save; the launcher passes it only when *Share Classic* is chosen and the
selected game advertises `classic-progress`. Separate remains the default for
missing, older and new settings; an unknown or malformed value blocks Play.
Covered in CTest: settings parse, format, round trip, unknown and malformed
values, refusal to overwrite an unknown choice, session and unused save paths,
the build-info capability, and in the launcher model: default after an update,
Play arguments for both choices, persistence, no copying when switching,
backups of both saves on a version switch, refusal on a game without the
capability, restore of the shared save leaving the Enhanced save alone,
and return to the untouched Enhanced save. The real game (`enhanced_gamepad.py
--case shared`) wrote Classic progress from Enhanced with sharing, read it
back in Classic, and reopened the untouched Enhanced save with separate
progress; `--progress` without Enhanced, with an Enhanced `--profile`, or
with an unknown value exits with status 2 before any window.

### Standalone update from 0.3.0

The released 0.3.0 updater already supports a paired launcher and game
update. Investigation found one defect: the 0.3.0 installer re-serializes the
game manifest with a formatter that predates the feature list, and records
the version without features, so 0.4.0 would have looked Classic-only and
*Check everything* would have reported damage. Launcher 0.4.0 now restores
the list once from the verified retained package (model test, with a mutant
check that fails without the fix). Release packaging now sets each game's
minimum launcher to its own version.

`packaging/make-upgrade-releases.sh` builds the v0.3.0 tag and this source
with disposable keys; `launcher_e2e.py --suite standalone-update` then
installs 0.3.0 with its own setup program and drives its own launcher:

| Desktop | Result |
| --- | --- |
| Linux packages, X11 (`mcr-desktop:24.04`) | ALL PASSED, 34 checks |
| Windows packages under Wine 11.23 (`mcr-desktop:wine`) | ALL PASSED, 35 checks |

Checked in both: 0.3.0 refuses a correctly signed feed whose package bytes
were altered; a 0.4.x launcher that cannot start returns to 0.3.0 and
cancels the pending game; the Classic save is untouched by both failures; the
0.3.0 launcher then finds 0.4.0, hands over to launcher 0.4.0, which switches
the game; the feature list is restored in the record and the manifest;
the Classic save and marker are byte-identical and backed up from 0.3.0; no
Enhanced save or preference is created; Play shows "Progress: Classic";
Enhanced defaults to separate progress and starts a fresh save; *Share
Classic* persists, Saves shows "Classic progress (shared)", Play opens the
Classic save and leaves the Enhanced save; *Separate* reopens the untouched
Enhanced save; launcher 0.4.0 shows *What's new* for a later offer, opens
its signed release page and installs nothing; offline rollback to 0.3.0 plays
Classic, and the return keeps both saves; the originals keep their canonical
hashes. Every feed in this run carries `notes_url`, so the 0.3.0 launcher
is also shown to accept the new field.

**Reproducibility of the published 0.3.0 (2026-12-21).** Rebuilding the
v0.3.0 tag with `packaging/package.sh` and its production settings
(`MCR_UPDATE_URL=https://nerver-zip.github.io/mini-car-racing-decomp/`,
`MCR_TRUST_ROOT_FILE=packaging/update/root-1.json`) gives Linux files that are
byte-identical to the published release: setup `7602f5ae…`, launcher
`36ee3cf1…` and game `92f8aacb…`, the SHA-256 values in the release's
`SHA256SUMS`. The Linux 0.3.0 under test is therefore the published program
with only its trust settings replaced. The Windows rebuild differs from the
published files (game `e757dfcb…` against `08abe3f0…`, launcher `c0c4fd8e…`
against `e88b2510…`), so this report makes no such claim for Windows.

**Limits.** The old launcher was rebuilt from the v0.3.0 tag with test
trust, because the published 0.3.0 trusts only the production root and the
live feed; this checks its updater code, not the published bytes, which are
identified by `build/mcre-01/legacy/a` and the signed feed. On Linux the
reproducible build above narrows the difference to the trust settings. The
[release-time check](RELEASING.md#updates-from-the-previous-release) with the
published download on the experimental channel and on native Windows has not
been run: no release or feed was published or changed. Unreachable and
expired feeds are covered by the main suite for the current launcher, not
re-run against 0.3.0 here.

### Release notes and the release page

`packaging/release-notes.py VERSION` writes the GitHub release notes that
`release.yml` now uses. It follows the owner's other projects: drive-tui's
`generate_release_notes.py` (first-parent commits grouped by Conventional
Commit type) and the GoReleaser groups of breathe and pomo (breaking changes
first, then features and fixes). Here, merge commits are read through their
pull request title and link to the pull request; direct commits link to the
commit. Any CHANGELOG.md section comes first. A stable version counts from
the previous stable tag. `update-feed.py sign` now signs each release's page
as `notes_url`, and the launcher's update offer has *What's new*, which opens
it. The address must be `https`, or the whole feed is refused.

Checked: `release-notes` (7 tests on throwaway Git histories: grouping,
pull requests against direct commits, prerelease spans, tag order and
reachability, the launcher summary limit), `update-feed` (page signed for new
and earlier entries, generated summary without a CHANGELOG section),
`launcher-trust` (accepted and refused addresses, altered address), and the
end-to-end suites below. Under `MCR_UI_TRACE` the launcher records the
address instead of starting a browser, so the standalone-update suite
presses *What's new* without leaving the container.

## Packages and platforms

The first gameplay comparisons and package checks used local 0.4.0 builds
from the working tree before the final launcher recovery change. The
programs below report `fe3580a8e9e6-dirty` with updates off. All six test
archives passed their SHA-256 checks. Each game's four files and each
launcher's six files matched the manifest sizes and hashes. Each game
package contained the executable, SDL, notices and a readme. The launcher
icon matched the one in the repository.

| Program used for the packaged checks | SHA-256 |
| --- | --- |
| Linux game | `41dc581437cf7cdc2dfdab8f73a5506621d28eedeae57571921def5410630861` |
| Linux launcher | `89e61605d2b675566e968f6cbd6f4363a8bd82816fe7242fb01ae1c9421c2964` |
| Windows game | `db69d712768aa3e191eaf82e9346b9d12e2bc7b5d818531dd5464e7c94e20386` |
| Windows launcher | `363a91afac1d0282a2c9294a76439d8393bae33622ff240fbf7cd61d645f7fbb` |

Seven Linux tests passed with AddressSanitizer and UndefinedBehaviorSanitizer
on the new controller, navigation, haptics, settings and SDL device code
and their test programs. The linked simulation and rendering libraries
were ordinary development builds.

The MinGW build ran 13 Windows test programs under 64-bit Wine, including
the SDL virtual-device tests. All 13 passed. With no locale configured,
four launcher tests had failed before setup when creating temporary
folders containing `é`. Running the same executables with the desktop
harness's UTF-8 locale fixed those failures. The eight rows emitted by
`enhanced-player-input --measure` matched Linux after normalizing line
endings. These are results for Windows binaries running on Linux.

The development build's `--check-data` found both pinned files and the
required fonts. Its build information advertised save schema 1, the four
feature keys, LAN rules 6, protocol 2 and arithmetic fingerprint
`259051f19e1a9626`. Its eight driving measurements also matched the
graphics-free Linux build.

Linux SDL 3.4.22 identified a connected controller as type `ps4` with
15 buttons, all six axes and reported vibration support. This was a
capability check. A later probe found no mapped or unmapped devices
and returned the hardware skip code 77. No motor command was issued to
a physical device.
Virtual controllers establish software behavior. No physical DualShock 3
was available. USB and Bluetooth pairing, driver exposure of trigger
pressure, per-device mapping, comfort and real motor strength remain
hardware checks. Serial-less identical units may exchange positions after
restarting or changing ports. The player guide explains how to check them.

For a physical DualShock 3 follow-up, record the OS, driver, SDL version
and connection for each USB and Bluetooth run. In **Live input**, check
rest, partial travel and full travel on both triggers separately, then
together. Verify that the car coasts with both released, that a half turn
differs from full lock and that a paused race stops an active effect. Try
the launcher motor test on each assigned controller. Disconnect one while
turning, reconnect it and check that held input stays suppressed until
release. Report the two motor responses and any controls missing from SDL.

### Checks on the packaged build

I rebuilt the Linux and Windows packages from `c85c966c44db` with updates
off. The six archive checksums, manifest revisions and every packaged
file's size and hash passed. These are local verification builds.

| Program | SHA-256 |
| --- | --- |
| Linux game | `7ea1e8641b262b73de539e095f871ee2562b0b45421beb4344ad695310bbf12c` |
| Linux launcher | `7ca7a1eeb78c77a5b7fb338db7640ec506891467875d210b68731a07407c2804` |
| Windows game | `f8c61b5b35d9520610c04c2b15c30caa5ca82e4774d8a4aa4bd715fb0793a38c` |
| Windows launcher | `1920fd735fb6ffca09dbb4302554cde1031fbff287a665d6895ecaf22ab9f82c` |

The packaged tests repeated installation and offline play on Linux
and Windows under Wine, controller setup, controller-only play, large
text and three upgrades from v0.3.0 (X11, Wayland at scale 2 and Wine).
All eight suites passed, including separate restores and the Classic-only
screen for the old game. The eleven in-game controller cases passed again.
All nine nonzero callbacks in this mixed-input run matched the requested
players, order and motor strengths. The unfiltered original-state suite
reproduced the [same 52 passes and 96 invalid cases](#original-evidence-and-its-limits).

I repeated the four LAN pairings with the same timing limits. Both peers
agreed on each journal. The eight-car run also verified proportional
driving offline after leaving the session.

| Linux host with | Agreed ticks | Journal digest prefix | Opening Hz, host / guest | p95 ms, host / guest |
| --- | ---: | --- | --- | --- |
| v0.3.0 guest | 1,408 | `c37de67bc8db386e` | 120.88 / 120.97 | 49.133 / 48.159 |
| Current Linux guest | 1,384 | `942f36fe6ded1751` | 121.03 / 121.03 | 51.159 / 44.938 |
| Windows guest under Wine | 1,396 | `89cc5b8ecf64200d` | 120.94 / 121.12 | 49.255 / 46.375 |
| Linux guest and five CPUs | 1,408 | `02102d581253bb55` | 120.73 / 120.79 | 52.134 / 40.987 |

### Replay with the shared Versus seed

I rebuilt both platforms at `0bcc5b2db6ba` and replayed all nine scenarios
on Linux. I repeated Versus on v0.3.0 with the same seed and reused the
other eight release runs. All [strict comparisons](#classic-checks)
matched again. Of 55 live images, 39 differed in Classic and 37 in idle
Enhanced. The release repeat also varied at 35 of those Classic positions
and all 37 Enhanced positions. Each remaining Classic image matched
a release sample. Three Time Trial starts matched tick 510 and the
Resume pointer matched six of 60 samples with the button held.
All 34 Versus images matched in both comparisons.

All eleven controller scenarios passed. In the mixed race SDL delivered
four nonzero pulses to player 1 and seven to player 2 in the expected
order and strength. The four LAN pairings above agreed for 1,392, 1,416,
1,432 and 1,420 ticks respectively. In Time Trial after the eight-car
session, the same controller produced 0.626599 steering and 0.709629
throttle at tick 498. The original-state suite again had 52 passes
and 96 invalid cases.

One installation under Wine timed out before copying began. Two isolated
reruns passed at the same limits. Changing the source retains the selected
folder. In both the failed run and one successful repeat, the test saw the
expected destination in the summary while the folder field still showed
only part of the typed name. The trace does not establish why the first
click failed to start the copy.

The [installer test](../analysis/qa_harness/launcher_e2e.py) now waits
for the new disc and the retained destination in the same frame without
retyping the destination. Installation, cancelling a copy and offline
play passed on Linux and Windows under Wine with that check. Upgrades
from v0.3.0 also passed under Wine and on Wayland at scale 2, including
restoring each save independently.

## Reproducing the checks

Run the portable and desktop tests from the repository root.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
ctest --preset core --output-on-failure -R '^state-oracle-local-'
build/core/mcr_enhanced_player_input_tests --measure
build/dev/mcr_sdl_gamepads_tests --capabilities
python3 analysis/scripts/verify_vehicle_resources.py original/asphalt-duell/AsphaltDuell.exe \
  extracted/asphalt-duell/datfile.dat
build/dev/mini-car-racing --check-data --data original/asphalt-duell \
  --exe original/asphalt-duell/AsphaltDuell.exe --dat extracted/asphalt-duell/datfile.dat
python3 tests/test_frontend_run_integrity.py
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_preservation_audit.py --check
```

The live Linux checks need the canonical files in the standard local
folders, SDL3 development files, Python Xlib, Xvfb and the
[desktop prerequisites](LAUNCHER.md). The harness uses a new private
display and temporary user directory per case.

```sh
mkdir -p analysis/raw/mcre-01
gcc -std=gnu17 -O1 -shared -fPIC analysis/qa_harness/virtual_gamepad.c \
  -o analysis/raw/mcre-01/virtual-gamepad.so -ldl
python3 analysis/qa_harness/enhanced_gamepad.py --game build/dev/mini-car-racing
cmake --preset release -B build/mcre-01/release
cmake --build build/mcre-01/release --target mini-car-racing
python3 -m analysis.qa_harness.lan_application --case grid --seats 21 \
  --exe build/mcre-01/release/mini-car-racing \
  --host-gamepad analysis/raw/mcre-01/virtual-gamepad.so
```

Add `--computers 5 --offline` to fill the grid and check that proportional
driving resumes in Time Trial. Add `--host-analog off` to check that a pad
with analog switches off sends digital commands. `enhanced_gamepad.py --case
shared` runs the save-choice launches. For the LAN version checks, build a
second game with `-DMCR_GAME_VERSION=0.4.1` and run `--case release
--guest-exe` with it, and `--case incompatible --guest-exe` with a 0.3.0 game. To use a different client, add
`--guest-exe "$CLIENT"`. For a Windows
client, pass the [Wine wrapper](QA-HARNESS.md#windows-peers-under-wine-mcr-18)
as the client and add `--wine guest`. Only the Linux host loads the virtual
controller. The standard loopback timing policy applies.

To compare with the old release, verify the v0.3.0 archive checksum and
extract the Linux game package into an ignored directory. Keep its
`lib/` directory next to the executable. Give `mini-car-racing` execute
permission if your ZIP tool did not restore it. Set `GAME` to the extracted
game and then to the candidate. Run each scenario on both and keep the
two run directories printed on success.

```sh
scenario=analysis/qa_harness/scenarios/frontend-time-trial-cycles.json
xvfb-run -a python3 analysis/scripts/mcr-frontend-scenario.py --fixed-previews \
  --exe "$GAME" "$scenario"
python3 analysis/qa_harness/classic_regression.py --strict-menus --pair "$OLD_RUN" "$CLASSIC_RUN"
```

The nine scenario names after the `frontend-` prefix are `keyboard`,
`profile-first-run`, `parity-time-trial`, `parity-versus-fun`,
`parity-split-championship`, `race-box-input`, `parity-fun-tracks`,
`time-trial-cycles` and `time-trial-ghost`.

To investigate a live sample, work on a copy of the scenario under
`analysis/raw/`. Give the copy its own name, end at the relevant step,
set `expected_final_state` to `time_trial_race` and remove assertions for
later steps. Compare decoded RGB bytes at 640 × 480, including the HUD.

- For `time-trial-cycles` use the first nine steps. The first and finish
  attempts use the same car and script. Set `MCR_QA_RACE_CAPTURE_TICKS`
  to `1:30` and every 30 ticks from `1:360` through `1:840`, separated by
  commas. Await `race1_840.ppm`. The script normally advances up to 30
  ticks per frame. Compare the exports to the earlier live capture.
- For `parity-time-trial` stop at `race_start`. Use a zero input mask
  from tick 0 through 600 with `race_ticks` true. A first search through
  tick 440 found the countdown. The paired check used ticks 1, 240, 358,
  359, every 12 ticks from 360 through 432 and every tick from 441 through
  540. Await the last export in place of the three-second delay.
- For `race-box-input` wait for the first race box, press Resume and keep
  the pointer down. Add 60 named `wait` steps with `screen_capture` true
  and `sleep` set to 0.08. The pointer advances every 50 ms. Counts and
  sampled phases will vary between runs.

To repeat the [additional race comparisons](#timing-and-pickup-placement),
make two more copies. Keep the full `time-trial-cycles` scenario and its
assertions. Request ticks 30, 420, 450, 480, 510, 540, 570 and 600 for
race 1. Await `race1_600.ppm` on all eight starts. For
`parity-versus-fun`, stop at `versus_race` with a neutral input mask
from tick 0 to 900. Request ticks 1, 30, 120, 240 and every tick from
300 through 720. Replace the five-second delay with a wait for
`race1_720.ppm`. Set `MCR_QA_VERSUS_SEED` in the scenario's `env` to
`"10000"`, then `"20000"`. Run each seed on both programs and compare
only runs with the same seed.

For the visible pickups, reuse the neutral Versus script with seeds
10127 and 10063. Request ticks 1, 30, 120, 240, 300, 359, 360 and then
every 30 ticks through 720. To sample the animation, repeat with ticks
720 through 900 in steps of five. Wait for the last export in each run.

For the keyboard check with a neutral controller, keep the original
baseline run. Add `--idle-gamepad analysis/raw/mcre-01/virtual-gamepad.so`
to the candidate scenario command and the comparison command. This starts
Enhanced in a temporary user folder, connects the virtual pad without
moving it and puts the captures outside the Classic cache. The comparator
requires the recorded fixture hash and reads the Enhanced save file.
Omitting the option refuses a mixed comparison.

For the CPU comparison, build the same `core` preset at v0.3.0 and at the
candidate revision with the same toolchain. Set `OLD` to the absolute
path of the release build's `mcr_versus_tracks`. The
[Championship probe](../analysis/qa_harness/versus_tracks.cpp) supplies
the same key generator to the human seat in both builds.

```sh
set -e
out=analysis/raw/mcre-01/cpu-comparison
mkdir -p "$out"
for level in easy medium hard; do
  for course in 0 5 10 15 20 25 30 35; do
    set -- extracted/asphalt-duell/datfile.dat --championship --course "$course" \
      --difficulty "$level" --seed 10000 --pilot-profile 24 --sample-direction 1200 --trace-cpus
    name="$out/$level-$course"
    "$OLD" "$@" > "$name.old.events" 2> "$name.old.cars"
    build/core/mcr_versus_tracks "$@" > "$name.events" 2> "$name.cars"
    cmp "$name.old.events" "$name.events"
    cmp "$name.old.cars" "$name.cars"
  done
done
```

Use the [launcher test images](MCR-19-LAUNCHER-REPORT.md) to exercise a
packaged installation. Give each run a fresh `--out` directory. The runner
replaces that directory and works on private copies of the game data.

```sh
qa=build/mcre-01/desktop
packaging/package.sh linux "$qa/a"
packaging/package.sh windows "$qa/a"
packaging/in-container.sh mcr-linux:24.04 gcc -std=gnu17 -O1 -shared -fPIC \
  -I/opt/sdl3/include -o "$qa/virtual-gamepad.so" analysis/qa_harness/virtual_gamepad.c -ldl
python3 analysis/qa_harness/launcher_e2e.py "$qa" \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --image mcr-desktop:24.04 --display x11 --suite enhanced --out "$qa-results"
```

Use `--suite production` for installation and offline play after removing
the source and download. Use `--suite controller` for launcher navigation,
holding a button across game exit, swapping controllers during play and
driving a Time Trial from a fresh Enhanced profile. Use `--suite large-text`
for high contrast, reduced motion and 200% text in the smallest window.
For `--suite upgrade`, use a separate folder with the released 0.3.0
downloads in `a/` and the new packages in `b/`. For Windows setup and upgrade, use
`--image mcr-desktop:wine --windows`. The two interactive virtual gamepad
suites use the Linux SDL adapter.

For signed updates, create two disposable test releases from the same
source. Their version numbers exercise the update sequence. They use
test keys and a local feed inside the isolated desktop. Never distribute
these packages.

```sh
feeds=build/mcre-01/releases
packaging/make-test-releases.sh "$feeds" linux windows
python3 analysis/qa_harness/launcher_e2e.py "$feeds" \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --image mcr-desktop:24.04 --display x11 --suite main --out "$feeds-linux-results"
python3 analysis/qa_harness/launcher_e2e.py "$feeds" \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --image mcr-desktop:wine --windows --display x11 --suite main --out "$feeds-windows-results"
```

Run `--suite paired-setup` on each desktop to test an upgrade that needs
the new launcher. This removes the new launcher from the disposable
installation before it can open and runs setup again after rollback.
For the other interruption checks, repeat with `--suite hard` and then
`--suite storm` in place of `--suite main`. Use
an empty output directory for each run and add `--timeout 2400`. The
randomized test logs its seed and determines the time range from the
first launcher switch. The distribution of observed versions can change.

To repeat the Windows checks locally, use a fresh build directory, the
[MinGW build image](MCR-18-DESKTOP-REPORT.md) and the Wine desktop image.
Run these commands in Bash. The fake game is a build dependency of the
launcher tests. The container gets the test programs and a fresh prefix.

```sh
win=build/mcre-01/windows-checks
packaging/in-container.sh mcr-mingw:24.04 bash -ec '
  cmake --preset windows -B "$1" -DCMAKE_PREFIX_PATH="/opt/mingw-sdl3;/opt/mingw-net"
  cp /opt/mingw-sdl3/bin/SDL3.dll "$1/"
  cmake --build "$1" -j2 --target mcr_{enhancements,gamepad,haptics,enhanced_player_input}_tests \
    mcr_{gamepad_navigation,gamepad_drive_input,sdl_gamepads,frontend_profile,lan_grid}_tests \
    mcr_launcher_{lifecycle,package,model,update}_tests
' bash "$win"
docker run --rm --init --network none --user 1000:1000 -e HOME=/home/player \
  -e LANG=C.UTF-8 -e LC_ALL=C.UTF-8 -e WINEPREFIX=/home/player/prefix \
  -e WINEDEBUG=-all -e WINEDLLOVERRIDES="mscoree,mshtml=" -e SDL_AUDIO_DRIVER=dummy \
  -v "$PWD/$win:/checks:ro" -w /checks mcr-desktop:wine xvfb-run -a bash -ec '
    xdpyinfo >/dev/null
    wineboot -i
    for test in ./mcr_*_tests.exe; do
      echo "$test"
      timeout 360 wine "$test" --measure
    done
    wineserver -w
  '
```

Keep the captures, logs, temporary profiles and virtual devices under
ignored local directories. For comparisons with the original, use the
[state oracle procedure](QA-HARNESS.md#run-a-comparison-suite). On a
checkout with local captures and the harness environment, run the full
matrix without a case filter.

```sh
py=analysis/raw/qa-harness/oracle-v1/env/bin/python
"$py" analysis/scripts/mcr_qa_harness.py oracle-suite --profile certification \
  --build build/core --json > analysis/raw/mcre-01/oracle.json
```

Check `certified`, `invalid`, `diverged` and each case's policy and error
report, even when repeating a previous comparison. The incomplete evidence
described above produces exit code 2.
