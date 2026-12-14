---
title: "MCR-15 Championship goal report"
summary: "Offline campaign routes, shared circuit simulation, evidence matrix, reproducible checks and remaining work."
category: tracking
status: in-progress
tags:
  - mcr-15
  - championship
  - report
---

# MCR-15 Championship

Review the [baseline, tooling and pinned hashes](../analysis/evidence/MCR-15-DIRECTION.md)
before reproducing these comparisons. The base is
`15fc0d24852c36889a4033c97298b51edab87f18` after PRs #25 and #26.
The private working files stay outside Git. This report uses the
[comparison levels](COMPARISON.md) and distinguishes prepared inputs, observed
original routes and native-only checks.

## What you can play

Single Player and local Multiplayer both start at the normal menus.
You can buy a car, race through all eight leagues, advance or lose
drivers and reach the Moon ending. Single Player can also load the
last promotion save. Local campaigns run for one session with one to
four humans on an eight-car grid. Network play remains outside this change.

The [uninterrupted comparisons](#uninterrupted-campaigns) cover a solo win,
a local win with one elimination and a local loss. The
[review build check](../analysis/evidence/MCR-15-SMOKE.md)
starts the application without QA flags and exercises New, Load and
all four local roster sizes through the second race. The longer
desktop tests use scripted keys.

## Architecture and rules

The [offline route](../README.md#quick-start-linux) goes through the existing
frontend and `RaceSession`. A `ChampionshipSession` owns the participants,
CPU queues, object RNG, ledger, starts and league state. A starting position
is a property of a participant. It never selects the driver's saved
controls, money or purchases. When a local player leaves, the surviving
profile slots feed both input sampling and viewport selection.

Both Championship and Versus instantiate `RaceDrivers` and use
`circuit_results` for classification and next-grid carry. One
`VersusResults::award` constructs the [same race row](../analysis/evidence/MCR-15-ACCOUNTING.md)
used by the panels and the Championship ledger. Credits combine rank,
100 per money event, 150 per attributed kill and 500 per event 2.
The first six places score 1000, 600, 400, 300, 200 and 100 points. The
remaining two score zero. The CPU purchase queue builder is shared by
fresh participants and [restored cars](../analysis/evidence/MCR-15-RESTORE.md).
The [vehicle catalog](../include/mcr/core/vehicle_catalog.hpp) supplies the
same prices, mount counts and equipment eligibility to the human garage
and the CPU queue. The display order of the front items stays in the menu.
Each mode owns its entry, shopping and progression rules.

[Eight leagues](../analysis/evidence/MCR-15-SETUP.md) each run five
courses twice, four laps per race. [Qualification](../analysis/evidence/MCR-15-PROGRESSION.md)
uses four distinct score bands on Easy and three on Medium and Hard in
Single Player. Local play uses inclusive point thresholds on the first
seven leagues. Both modes use the leading band on Moon. Saved promotion
checkpoints belong to Single Player. A mid-league quit discards changes
since promotion. The final outcome does not overwrite the League H checkpoint.
The [ending path](../analysis/evidence/MCR-15-ENDING.md) presents failed
local drivers before DAT 359 playback for survivors. Networking is outside
these two offline selectors.

## Coverage matrix v2

| ID | Mode, setup and scope | Evidence and remaining limit |
| --- | --- | --- |
| FIX-W | Versus, courses 0–4 and full-grid controls | Resolved and confirmed by the owner. [Archived frontend comparison](../analysis/evidence/MCR-15-DIRECTION.md#archived-frontend-comparison). With seven CPUs, maximum money, full motor and tires on course 0, 37c8c3e displayed Wrong Way at tick 453. MCR-15 displayed Last Lap. The fix was already in main. The current P0 counter matched the original through tick 480. A separate reverse/recovery quirk remains. |
| FIX-D | X11 and native Wayland, all seven playable routes | [Lifecycle](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md) and [desktop runs](../analysis/evidence/MCR-15-SMOKE.md). Window replacement reproduced and corrected. On two virtual Sway outputs, 49 launch attempts preserved the selected output, native surface, toplevel and renderer, including failed launches. Physical multi-monitor placement on the owner's compositor still needs checking. |
| C1 | New Single Player, one human and seven CPUs, course 0, Easy/Medium/Hard | [Original launch pairs](../analysis/evidence/MCR-15-ROSTER.md). Strict repeats and native comparison through 480. Native Medium desktop cancellation to race two. [All three difficulties](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons) have paired first finishes, full per-tick ledgers, settlements, CPU purchases and 481 samples of DAT 1. |
| C2 | Local, one to four seats with CPU fill | [Ownership](../analysis/evidence/MCR-15-LOCAL.md) and [desktop runs](../analysis/evidence/MCR-15-SMOKE.md). All 12 opening pairs passed with 481 motion samples per car and exact local latches. The [review build comparison](../analysis/evidence/MCR-15-VIEWS.md#full-panels-at-the-first-settlement) passed all 18 ledger cases, 197 registered race frames and 36 sound request comparisons. The [paired finishes](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons) cover settlement and 481 samples of the second race before elimination. |
| C3 | Course 0, seeds 10000, 10041 and 20000, eight cars | [Pickup comparison](../analysis/evidence/MCR-15-PICKUPS.md). Medium Single Player and four-player Hard include per-driver collections and settlement. Every money position changed on returning to DAT 0–4. In the seed 10041 pair, row 0 collected slot 0 once at tick 480. [Recorded poses](../analysis/evidence/MCR-15-PICKUPS.md#two-cars-reach-the-same-cash-pickup) establish that row 1 also qualified. All 28 prepared variants and 262 synthetic contention and height checks matched. |
| C4 | Both offline selectors and shared circuit results | [Accounting](../analysis/evidence/MCR-15-ACCOUNTING.md). 32 prepared x86 rows including cancellation. On Easy, the eight visible result rows, rating and next balance agree after a four-lap race. The [ledger pairs](../analysis/evidence/MCR-15-ACCOUNTING.md#completed-paired-comparisons) reconcile events, balances, stable ties and next-race purchases. Two [input-only cancellation pairs](../analysis/evidence/MCR-15-ACCOUNTING.md#ten-race-cancellation-controls) matched ten interrupted races each, including both ordered local notices. |
| C5 | Fresh and restored CPUs | [Recorded and live controllers](../analysis/evidence/MCR-15-ROSTER.md#recorded-and-live-controllers) matched 95,036 decisions in 28 opening pairs. On the same car, [profiles 6 and 17](../analysis/evidence/MCR-15-ROSTER.md#which-drivers-were-fastest-on-the-same-car) each led five of 18 prepared native comparisons. All [3,072 initialized controller words](../analysis/evidence/MCR-15-ROSTER.md#profile-initialization-on-a-fixed-car) matched on a fixed car across three difficulties. [Eight-league histories](../analysis/evidence/MCR-15-ROSTER.md#identities-across-eight-leagues) matched 4,560 name reads per pass. Prepared x86 shopping on 64 profiles matched 5835 snapshots, 134715 queued triples and 88570 draws. The [independent B restore pair](../analysis/evidence/MCR-15-RESTORE.md#original-league-b-shopping-control) caught an incorrect cap on four cars and a mislabeled RNG call. All 436 setup draws and equipment matched after correction. |
| C6 | All eight leagues, both modes and all three difficulties | [240 prepared qualification vectors](../analysis/evidence/MCR-15-PROGRESSION.md). The [uninterrupted Single Player pair](../analysis/evidence/MCR-15-PROGRESSION.md#uninterrupted-single-player-league) reached B with matching accounts over 134633 updates. The [local promotion pairs](../analysis/evidence/MCR-15-PROGRESSION.md#natural-local-promotions) matched 136654 updates with two qualifiers on Easy and 132637 with one of four on Hard. The maximum motion difference across the three cases was 9.095 × 10⁻¹³. |
| C7 | Single Player native saves loaded in original | [Restore](../analysis/evidence/MCR-15-RESTORE.md). Prepared B and H pairs match 481 ticks with 509 and 684 setup draws. [C–G pairs](../analysis/evidence/MCR-15-RESTORE.md#original-loads-of-earned-checkpoints-c-through-g) use earned native saves. Native restarts from earned B and H saves reached wins. [Save lifecycle](../analysis/evidence/MCR-15-RESTORE.md#overwrite-defeat-and-quitting-between-promotions) checks all seven checkpoints for overwrite, quitting and loss. Original overwrite used a prepared save. The first input-only promotion wrote the same 614-byte block in the original and native profiles. |
| C8 | 40 course resources and 80 scheduled starts | The [full panel check](../analysis/evidence/MCR-15-VIEWS.md#full-panels-at-the-first-settlement) compared 54 screens across 18 cases. The independent native sweep finished 40/40 with seven CPUs, maximum upgrades and 60000 tick cap. All 40 resources also appeared twice in each [uninterrupted comparison](#uninterrupted-campaigns). |
| C9 | Final league, DAT 35–39 | The first [opening pairs](../analysis/evidence/MCR-15-MOON.md) used a loader substitution for 36–39. Two [earned-save pairs](../analysis/evidence/MCR-15-MOON.md#ten-race-motion-comparisons) later covered all ten H races with no substitutions, including movement, contact, push and recovery. |
| C10 | Theme 5, all models and upgrade combinations | 1728 native setup checks. Prepared DAT 35–39 maximum motion error 1.78 × 10⁻¹⁵ over 481 ticks each. [Prepared x86 controls](../analysis/evidence/MCR-15-MOON.md#additional-motion-controls) matched all 20,215 checks. The probe supplies the landing plane. The two H pairs covered 6747 and 7592 complete flights. |
| C11 | Both terminal policies | Native tests cover 256 survivor masks. In two winning desktop seasons the winners reached all 2,079 film frames and returned to the menu. The local route first dismissed Bravo's elimination notice. An earlier local run dropped five frames. The x86 decoder comparison matched all 111,767,040 ending pixels. The soundtrack played in both fixed-quantum native recordings. One recording was gap-free over the measured interval and the other had two 21.33 ms gaps. Physical audio remains unverified. [Desktop seasons](../analysis/evidence/MCR-15-SMOKE.md#complete-native-desktop-seasons), [decoder comparison](../analysis/evidence/MCR-15-ENDING.md#ending-decoder-comparison), [audio controls](../analysis/evidence/MCR-15-ENDING.md#generated-signal-through-the-native-audio-backend). |
| C12 | Retained modes and oracle | Use the unfiltered [suite](QA-HARNESS.md#run-a-comparison-suite). The desktop and asset tests cover separate behavior. No certification result implies universal parity. |

## Reproduction

See [the Championship protocols](QA-HARNESS.md#championship) for each
capture, repeat, endurance and desktop command. Rebuild both presets locally.

```sh
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_preservation_audit.py --check
python3 analysis/scripts/mcr_qa_harness.py oracle-suite --profile synthetic --build build/core
analysis/raw/qa-harness/oracle-v1/env/bin/python analysis/scripts/mcr_qa_harness.py oracle-suite --profile certification --json
```

### Local validation

Candidate `07c4bcdffa513ae442b54a53e1a05f0165955e0d` passed 282 core
tests, 291 dev tests and all 27 synthetic oracle cases. Both presets
skipped the optional historical body-vertex capture. Core disables the
full movie decode, which passed in dev. The preset and synthetic logs
are private under `analysis/raw/mcr15/validation100/`.

The expanded synthetic suite passed 27 of 27 cases in the local Python
3.13 environment with NumPy 2.5.5 and Unicorn 2.1.4. A second run from a
source copy without original data or capture directories also passed
27 of 27. An earlier run in the same Python environment skipped five
image tests before NumPy was installed. The full certification run uses
the environment with those checks enabled.

The cached 360-tick Time Trial viewer test timed out at 120 seconds with
the debug viewer. The same fixture passed in 34.715 seconds with a fresh
release viewer, including its five image comparisons. A subsequent run
passed all 394 Python tests with the release viewer and cached fixture
enabled. An earlier lower-priority rerun hit the five-second limit in
a headless input helper argument check. That check also passed when
repeated at normal priority.

The earlier pre-commit core CTest run passed 282 tests, with one
skipped diagnostic that requires the historical native body vertex
capture. The core preset disables the full movie decode. The restored
Versus grid comparisons passed, including the full-grid rematch.
The dev run passed 291 tests with the same optional diagnostic skipped.
The full movie decode passed in dev. Separate probes for prepared
pickups, flight, CPU shopping and CPU initialization passed in both
presets. The worktree's unfiltered certification passed all 148 cases
with `certified=true`, including all required coverage rows. These
results precede the final candidate commit. That commit requires its
own recorded certification.

The combined fixes and updated desktop tests were checked locally with
both complete presets. On base `e1af3c8`, the tracked worktree diff had
SHA-256 `2194a667d73dce7e6fe3d3b030eda398b54c983bf37e4379baa8015947e9bc23`
throughout the runs. Core reported 281 passes and dev 290. The sole
failure in either run was `docs-validator-unit`. Its temporary fixtures
were under the checkout, so Git looked in the enclosing repository.
The targeted CTest reruns passed in both presets with
`GIT_CEILING_DIRECTORIES` set to the fixture parent. That gives 282 and
291 passed cases across the full runs and targeted reruns, respectively.
Each preset skipped the optional historical vertex capture test. Core
also disabled the MSD decode, which passed in dev. Private run logs are
under `analysis/raw/mcr15/validation91/`.

The repeat under `validation96` finished both full presets with zero
failures. Core passed 282 tests, skipped the historical native vertex
capture, and disabled the full movie decode. Dev passed 291 tests,
including the movie decode, and skipped the same historical capture.
The documentation validator passed in both presets with private
scratch inside the checkout. These runs preceded the direct PipeWire
option and the added comparator controls.

The asset-free circuit ledger tests reject a swapped award recipient,
a duplicate settlement, a changed pickup slot, a changed order for tied
drivers, an altered RNG draw, and a missing promotion save. The tests also
swap standings flags between two drivers while keeping the qualifier count,
change the lunar gravity bits while preserving the motion stream, and
swap two viewports while preserving the frame's pixel histogram.

#### Combined worktree certification

On 2026-12-14, the unfiltered `mcr.oracle-suite.v1` run against
`build/core` returned `certified=true` in 2,589 seconds. All 148 cases
passed, with 23 complete coverage rows and 11 named repeat cases.
The verifier checked the case order, executable digests, base commit
`e1af3c8` and tracked diff SHA-256
`0a969d89bf70c4ee35fbbe1ca2f1519e0ff08832ba0361e19e3d7e5904d9f352`.
This identifies the tested local worktree before this report update.
The verified summary and report are private under
`analysis/raw/mcr15/cert94/`. The report SHA-256 is
`e8ae96083be585810dfdb0138466be72029a97a47b4dd11e9cd608fbc2ff55c0`.

An earlier attempt on the same source and binaries passed 143 cases.
Five long league producers were invalidated by `EDQUOT` while writing to
`/tmp`. A targeted system-call trace identified the failed writes. The
unfiltered retry moved `TMPDIR` to disk-backed private scratch. Every
affected case passed its strict reference repeat, exact discrete
comparisons and motion tolerance of `1e-6` under
`mcr.championship-league.v1`.

| Case | Matching ledger ticks | Maximum absolute error |
| --- | ---: | ---: |
| Solo Easy, first league and next start | 134,633 | 3.553e-15 |
| Two-player Easy, first league and next start | 136,654 | 7.550e-15 |
| Four-player Hard, first league and next start | 132,637 | 2.274e-13 |
| Moon win, ten races from an earned save | 202,648 | 5.329e-15 |
| Moon loss, ten races from an earned save | 293,374 | 8.123e-13 |

The whole-season comparisons and physical multi-monitor checks retain
the scope and limits documented below. A generated audio control
reproduced gaps in the private live audio path. With a fixed private
graph cycle, two release ending runs matched 205 and 204 of 205
audible windows, respectively. Both presented all 2,079 video frames.
The second contained two 21.33 ms gaps. The cause and physical playback
continuity remain open. The direct PipeWire CLI control matched all 205
audible windows with zero measured drift, no gaps of at least 5 ms in the
measured interval, and no video drops. Physical playback remains open.
[Ending audio evidence](../analysis/evidence/MCR-15-ENDING.md#direct-pipewire-controls).
Certification on the eventual PR head remains outstanding.

#### Earlier checks

After correcting the ending header check, the full dev suite passed
259 tests and core passed 250. Both skipped six private inputs. The
historical vertex capture, late-grid pair, default and effect grids
and full-grid rematch were unavailable. The core preset disables the
full MSD check, which passed in dev. The earlier dev run skipped five
additional checks before the Unicorn package was on the Python path.
An earlier core audit failure identified stale generated evidence links.
Regeneration and both full reruns passed. The first frontend report covered 503 edges. Modelling ordinary race
reports and partial eliminations raised this to 516. Of these, 421
have original observations, 19 have static evidence, 14 are inferred
and 62 have no original evidence. Native scripts or unit tests
exercise 367 edges. The five missing grid checks passed on a later
core rerun after restoring eight local captures from a verified archive.

Those CTest reruns used the same preset commands with `-j3` and
the local Unicorn 2.1.4 module on `PYTHONPATH`. The unfiltered suite
uses the documented virtual environment directly. These CTest and
[desktop results](../analysis/evidence/MCR-15-SMOKE.md) are separate
from the readiness matrix.

The first draft at `6bbbe49` passed the 94-case unfiltered
`mcr.oracle-suite.v1` registry with `certified=true`. At `e12f0a4` all 99 cases passed,
including the Easy two-player opening and four prepared resource probes
for DAT 36–39. The current registry requires 148 cases. It includes
six new restoration pairs, the other eleven local openings, eighteen
ledger pairs, seven full league pairs, synthetic ledger, shopping and
flight checks, and prepared pickup, profile, shopping and flight comparisons.
The complete run includes H1–H6, N1–N4, E1–E4 and Championship
launch, restore, Moon, local, finish, collections and rules rows.
Independent original pairs in those rows are additional to the eleven
standalone strict repeats. See the PR for the final SHA and outcome.

### Uninterrupted campaigns

Use the [current season commands](QA-HARNESS.md#complete-championship-seasons)
for release replays. The three [pinned journals](../analysis/evidence/MCR-15-SEASONS.md)
cover a solo victory, two local players with one winner and a loss
for both players. They use key timing to exercise different outcomes
in H. All 240 races start through ordinary Championship progression.
| Easy campaign | Updates | Largest absolute motion error | After the last rating |
| --- | ---: | ---: | --- |
| Single Player | 1,348,930 | 5.589 × 10⁻¹³ | Champion, film 359, frontend |
| Local, two players | 1,405,356 | 8.248 × 10⁻¹³ | Bravo out, Alpha champion, film 359, frontend |
| Local, both eliminated | 1,409,627 | 1.137 × 10⁻¹³ | Alpha out, Bravo out, frontend without film |

The [simulation comparison](../analysis/evidence/MCR-15-SEASONS.md#full-season-comparisons)
checks discrete decisions such as points, credits and elimination
exactly. Motion uses a `1e-6` absolute limit. The separate 88-field
lunar check had zero numerical error. It recorded differences in
the sign of zero. All three campaigns also passed
[strict independent repeats](../analysis/evidence/MCR-15-SEASONS.md#comparison-policy)
over the same 80 races. The [desktop check](../analysis/evidence/MCR-15-SMOKE.md#complete-native-desktop-seasons)
feeds the same purchases and keyboard inputs through the menus. It
checks the panels, window identity, save writes and return path.
The solo desktop run matched all 167 settlement and promotion panels
and 80 pre-race menus. Nine of its 80 sampled race views differed
around Nitro effects. Both two-seat replays matched every settlement,
promotion and dismissal panel. Each matched 150 of 160 pre-race menus
and 71 of 80 race views. The ten menu differences on each route were
confined to the second driver's Moon rank field. See the
[frame comparisons](../analysis/evidence/MCR-15-VIEWS.md#two-seat-desktop-replays)
and [cosmetic state diagnostics](../analysis/evidence/MCR-15-VIEWS.md#continuous-solo-replay).

The [three-player Medium comparison](../analysis/evidence/MCR-15-BOUNDARIES.md#divergence-on-the-original-three-player-medium-route)
confirmed the first 39 settlements and found a movement divergence on
race 40 in the earlier implementation. Swarmer constructor rounding
caused that divergence. A corrected replay reproduced the first 39
journals byte for byte and matched all 60,000 race-40 updates against
the retained original with maximum motion error `4.441e-16` and exact
discrete fields. Both reached the capture limit under those controls. Later
runs use the corrected input journal below.

The corrected native three-player journal completed 80 races. Alpha and
Bravo were eliminated at the seventh promotion. Charlie continued in
participant row 2 with profile slot 2 and reached the final loss. The
season checker now verifies survivor bindings and the reduced menu roster
against the pinned journal. Its SHA-256 is
`7ba036e54c2eac78f5c509799b3ba4e8eb850c0edcc01058e1955ce41ee74b15`.
This superseded journal completed in the native simulator and
keyboard pilot. Its original capture ended after 68 settlements.

The revised original run later matched 68 settlements and 544 result
rows before the harness capped race 69. The [owner-immunity correction](../analysis/evidence/MCR-15-BOUNDARIES.md#owner-immunity-after-the-shooter-is-destroyed)
matched the original over ticks 704–752 on that race. The corrected
native pilot reproduced the first 68 journals byte for byte, completed
all 80 races and retained Charlie in profile slot 2 after the seventh
promotion. Its new journal has SHA-256
`c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99`.
The corrected original run completed all 80 races and matched 640 ordered
result rows. It preserved all eight save blocks and returned to the
frontend after Charlie's final elimination. The full per-tick
comparison identified two health differences on race 72. The
[landing correction](../analysis/evidence/MCR-15-BOUNDARIES.md#projectile-contact-after-moon-landings)
matches both fragment-contact windows and reproduces the same native
journal. The corrected full comparison and independent repeat check
the surrounding campaign.

The asset-free route test also drives a prepared three-player campaign
through production menu actions and settlement. It checks two successive
elimination notices, then uses the next launch's actual input and viewport
maps to check that the sole survivor keeps profile slot 2. Keys from the
eliminated profiles leave the survivor's throttle idle. The survivor's
throttle key updates race row 2 only, and the single viewport follows that
row. This test supplies the finishing order.

Focused validation passed all 50 circuit replay tests and all 27 synthetic
oracle cases. Core and dev both passed the championship route, input and
viewport tests. Dev also passed the native renderer, frontend navigation
and profile tests. The four ledger cases affected by the temporary rank
experiment all passed after restoring the per-driver display and rebuilding.
The interrupted full preset runs do not count as passes.

The [current release desktop replays](../analysis/evidence/MCR-15-SMOKE.md#release-80-race-desktop-rechecks)
finished all 80 races in solo Easy and three-player Medium. Both checked
640 ordered result rows against their native journals. The solo route
wrote all seven promotion saves and returned after the winning film.
On the three-player route, the garage switched to profile slot 2 after
two elimination notices at race 70. Charlie finished the last ten races
alone and the final loss skipped the film. The local save blocks stayed
unchanged. These replays confirm native progression through the desktop
and the actual return path.

The four-player Easy primary comparison and independent repeat passed
all 1,413,218 updates and 80 settlements. The largest motion error in
the native comparison was `1.137e-13` under the existing `1e-6` limit.
The lunar check covered 205,881 updates with zero numerical error.
Both originals dismissed all four drivers, returned to the menu
without film playback and preserved all eight campaign save areas.
The owner-immunity candidate reproduced the native ledger byte for byte.
The [four-player evidence](../analysis/evidence/MCR-15-SEASONS.md#four-local-players-on-easy)
retains the first yaw divergence and the corrected comparison.

The [four-seat desktop comparison](../analysis/evidence/MCR-15-VIEWS.md#four-seat-desktop-replay)
matched 80 race frames and 171 results, rating, promotion and dismissal
panels. The earlier Moon Rank display differed in 30 of 320 pre-race
menus. The [rank correction](../analysis/evidence/MCR-15-PROGRESSION.md#rank-display-in-the-local-moon-menu)
matches 50 sampled original rank labels from the three- and four-seat
campaigns. The [three-seat desktop comparison](../analysis/evidence/MCR-15-VIEWS.md#three-seat-desktop-replay)
records full-frame visual differences separately from the matching
status strips and map.

### Earlier release after the landing and turn corrections

The [desktop runs](../analysis/evidence/MCR-15-SMOKE.md#complete-native-desktop-seasons)
replayed the two winning seasons through the actual menu and garage.
The release application kept a single window throughout each run and
matched all 1280 result rows. Single Player wrote seven promotions.
The local profiles retained their original Championship bytes. These
checks use scripted keys and accelerated rendering. See the [QA procedure](QA-HARNESS.md#complete-championship-seasons)
for both the desktop and original comparisons.

Release `mcr_versus_tracks` SHA-256
`96bd32e8c7077a09b30706a8665cd511718fa0794dc9a0d2d60eae1e46d05938`
completed 80 races in both of these earlier Easy wins. The pilot supplies
keyboard decisions and ordinary purchases. All awards come from
the race simulation. The Single Player pilot finished 5400 to 5300.
With two local seats the first two drivers finished on 5000 and 4400
ahead of a CPU on 4300. The following invocations used that binary
and the default seed 10000. The subsequent simulation corrections
changed results for those same inputs.

```sh
track=build/release/mcr_versus_tracks
dat=extracted/asphalt-duell/datfile.dat
"$track" "$dat" --season --difficulty easy --pilot-profile 32 --max-ticks 60000
"$track" "$dat" --local-season 2 --difficulty easy --max-ticks 60000
```

Recording the seven promotions in a new directory with
`--record-promotions DIR` produced the same Single Player log byte
for byte. Both logs have SHA-256
`6dad3e154d8e4f05d3f59e5b9fe81b1266dfc0e815ca20ad9697362b2904c137`.
Pilots 24, 25, 26 and 30 finished all 80 Single Player races and lost.
Pilots 22 and 27 reached the tick cap on race 18. In a
[separate input test](../analysis/evidence/MCR-15-DIRECTION.md#separate-native-directional-pad-loop)
a brief left turn let pilot 27 leave a recurring pad contact.
The [Moon save replays](../analysis/evidence/MCR-15-ENDING.md#return-from-the-terminal-league)
start in fresh processes and exercise the last ten races separately.

### Latest native roster matrix

Release `mcr_versus_tracks` SHA-256
`c56af7baa446b4c4ef100d94ee73fbcdd13aa3d8b42fb880c300fd797f692575`
ran pilot 24 for all three difficulties and all five roster settings.
The completed runs cover 1,030 races and 17,971,110 updates, including
tick zero. All starts follow the scheduled course order.
The three-player Medium pilot hit the tick cap on race 71. The
[repeat with a six-tick later first input](../analysis/evidence/MCR-15-BOUNDARIES.md#reproducible-alternate-start)
reproduced the first 70 races and reached the final rating. The total
uses the complete replay for that row, so the two prefixes are counted
once. Every completed run in this matrix ended without a human title.
The separate winning journals above use different input schedules.

Each digit counts the humans starting one league, beginning at A. A
shorter sequence ends in elimination. The separate fresh-grid sweep on
the same binary passed all 40 courses at maximum upgrades.

| Mode | Easy | Medium | Hard |
| --- | --- | --- | --- |
| Single Player | 11111111 | 11111111 | 1 |
| Local 1 | 11111111 | 11111111 | 1111111 |
| Local 2 | 22222222 | 22222222 | 22211 |
| Local 3 | 33333333 | 33333333 | 32221 |
| Local 4 | 44444444 | 44433333 | 43211 |

### Earlier native roster matrix

With pilot 24, the same release completed 990 races across 15 fresh
seasons, or 17,224,343 updates including tick zero at each launch.
Every run reached a result without hitting the 60,000 tick cap. All
990 course IDs followed the five-course sequence twice per league.
The independent sweep also finished all 40 resources with seven CPUs
and maximum upgrades.

Each digit below counts the humans starting one league, in order from
A to H. A shorter sequence ends at elimination. All rows reaching H
lost the title except Local 2 Easy. For example, Local 4 Hard lost one
driver after A and another after B. One human remained for D and E.

| Mode | Easy | Medium | Hard |
| --- | --- | --- | --- |
| Single | 11111111 | 1111111 | 1 |
| Local 1 | 11111111 | 1111111 | 11111 |
| Local 2 | 22222222 | 22222222 | 22211 |
| Local 3 | 33333333 | 33333333 | 32211 |
| Local 4 | 44444444 | 44433331 | 43211 |

Use the commands above with `--pilot-profile 24`, varying difficulty
and seat count. A loss returns 1. Check the final `championship_won`
line and each race's `status=PASS` separately. For the independent
sweep use `--championship --all-tracks --upgrade 5 --max-ticks 60000`.
These checks drive the native simulation and frontend actions headlessly.
They do not establish desktop presentation or a complete original season.

### Earlier native endurance runs

The following results precede the landing and turn corrections.
They document the previous release and are retained for comparison.

The keyboard pilot takes discrete driving decisions from profile 24.
It supplies no finish positions, balance changes or qualification flags.
The human seats use stock model 0 and spend earned credits. A first
exploratory run with the pilot buying any affordable upgrades stalled
on race 76, the return to DAT 35. All seven CPUs finished but P0 had
no finish by tick 60000. The subsequent strategy saves for motor levels
before tires and armor. The earlier failure remains a limit of the pilot.
No warning thresholds, AI rules or game difficulty were adjusted for it.

Each cell below shows the last race reached and the number of humans
entering that race. The 15 runs used seed 10000 and pilot 24. All 990
starts followed the schedule and each run ended in a rating decision.
The pilot won two titles. The other runs ended with no human champion.
The QA tool returns exit 1 on a loss. All 990 race summaries returned
`status=PASS`, which requires a race exit, the first human finishing
and all computers moving. It does not require every driver to finish.

| Difficulty | Single | Local 1 | Local 2 | Local 3 | Local 4 |
| --- | --- | --- | --- | --- | --- |
| Easy | 80 / 1 | 80 / 1 won | 80 / 2 | 80 / 3 | 80 / 4 won |
| Medium | 70 / 1 | 70 / 1 | 80 / 1 | 80 / 1 | 70 / 3 |
| Hard | 10 / 1 | 60 / 1 | 60 / 1 | 40 / 1 | 50 / 1 |

Easy Single Player and two-player Easy local play both completed all
80 races with that strategy. Each reached the final rating without a human
winner. The runs exercise the native session and simulation. They do not
render the races or compare a whole championship against the original.
The separate route test supplies prepared finishes, saves at each
promotion and verifies the winning path through all eight leagues.

Local Easy with one player reached the final lead at 5900 points to
5200. With three seats the best human had 4600 against 5600. With four
seats Delta led at 5400 points, followed by Alpha at 4700. The two-seat Medium run illustrates why
the log reports the driver alongside each ID. Participant 1 had 1500
points and failed in League A. The replacement CPU at the same ID led
the Moon table with 6400. Human participant 0 finished on 3500.

A separate Easy Single Player run with pilot 27 won after 80 races,
scoring 6000 versus 4400. The same scores repeated with promotion
recording enabled. Only
the keyboard pilot changed. Pilot 24's [earned Moon checkpoint](../analysis/evidence/MCR-15-SMOKE.md#earned-league-h-load)
also loaded from the ordinary menu in a fresh release process. In the
endurance tool, the same pilot won after a fresh start from that save.
The start of a loaded league rebuilds the CPU setup, so it need not
repeat the uninterrupted simulation.

Trading for model 5 with earned credits at the first Moon garage also
completed all 80 races on Easy in both Single Player and two-seat local.
Neither won. The single pilot won races 79 and 80 but finished behind
the leader by 4800 to 6700. The winner is determined from the league
rating. Model 6 and 7 trades also finished without the single-player title.

### Owner checks

Run from the repository root on the desktop being tested. Use the release
binary under review. This creates a separate profile and keeps the trace
private. Follow the [player instructions](../README.md#run-with-local-game-data)
for the local DAT and system font.

```sh
umask 077
mkdir -p analysis/raw
check_dir=$(mktemp -d analysis/raw/mcr15-owner-XXXXXXXX)
game=build/release/mini-car-racing
sha256sum "$game" > "$check_dir/build.sha256"
MCR_WINDOW_TRACE=1 "$game" --profile "$check_dir/profile.ini" \
  2> "$check_dir/window.log"
```

1. Move the window to the second monitor and resize it. Start a race,
   pause, resume, then cancel. Return through the results and start again.
   Finish a race and return to the menu. At each handoff check that the
   monitor, window position, size and keyboard focus stay where you left
   them. Repeat in fullscreen if the compositor supports it.
2. Run the same handoffs in Time Trial, Versus, each of the three Fun modes,
   and solo and local Championship. On Wayland, the trace should keep the
   same surface and toplevel addresses. On X11, check the XID. When available,
   `renderer_instance` should remain the same on either backend. Record the
   route and whether it was windowed or fullscreen if a handoff changes
   the placement. Window placement on physical monitors remains open.
3. In local Championship, give each driver distinct keys. When one leaves
   at a promotion, check that the survivor can still drive and retains
   their car and credits. For a solo save check, quit partway through a
   promoted league and relaunch with the same disposable profile. Load
   should resume at the promotion.
4. On the final league, check the first course and its return five races
   later. Observe sound output, final playback and the return to the menu
   on the target desktop.
