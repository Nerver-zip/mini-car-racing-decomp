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
Only the mode-specific entry, shopping and season transition policies differ.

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

## Coverage matrix v1

| ID | Mode, setup and scope | Evidence and remaining limit |
| --- | --- | --- |
| FIX-W | Versus, courses 0–4 and full-grid controls | [Direction evidence](../analysis/evidence/MCR-15-DIRECTION.md). Reproduced the historical nearest-line error. The current crossing logic was already in main. Original and native agree on a bounded reverse/recovery quirk. The max-money, full motor and tires, seven-CPU course 0 opening pair matched for 481 ticks without a P0 warning. The owner's exact incident is unresolved. |
| FIX-D | X11, renderer handoff and desktop races | [Lifecycle](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md) and [route checks](../analysis/evidence/MCR-15-SMOKE.md). Window replacement reproduced and corrected. Physical multi-monitor and Wayland placement remain open. |
| C1 | New Single Player, one human and seven CPUs, course 0, Easy/Medium/Hard | [Original launch pairs](../analysis/evidence/MCR-15-ROSTER.md). Strict repeats and native comparison through 480. Native Medium desktop cancellation to race two. Easy input-only finish and 481 samples of DAT 1. Medium and Hard normal original finishes remain open. |
| C2 | Local, one to four seats with CPU fill | [Ownership](../analysis/evidence/MCR-15-LOCAL.md), [views](../analysis/evidence/MCR-15-VIEWS.md) and [desktop runs](../analysis/evidence/MCR-15-SMOKE.md). The two-player Easy trace checks both command latches and 481 motion samples for all eight cars. The x86 jump table confirms the three- and four-seat rectangles. Narrow HUD placement remains approximate. No original full local campaign replay. |
| C3 | Easy, course 0, seed 10000, eight cars | [Pickup comparison](../analysis/evidence/MCR-15-PICKUPS.md). Ordered objects and row 7 collection at 776. Contention has native test coverage. Other seeds and same-tick contention in the original remain open. |
| C4 | Both offline selectors and shared circuit results | [Accounting](../analysis/evidence/MCR-15-ACCOUNTING.md). 32 prepared x86 rows including cancellation. On Easy, the eight visible result rows, rating and next balance agree after a four-lap race. The internal event ledger and local settlement need separate captures. |
| C5 | Fresh and restored CPUs | [Roster](../analysis/evidence/MCR-15-ROSTER.md). Launches on all difficulties plus Easy B and H restores. Observed RNG sites and resulting equipment. Internal pending queues have partial evidence. |
| C6 | All eight leagues, both modes and all three difficulties | [240 prepared qualification vectors](../analysis/evidence/MCR-15-PROGRESSION.md). Native tests cover replacements, flags, ties, elimination and terminal ordering. Natural original transitions remain partial. |
| C7 | Single Player native saves loaded in original | [Restore](../analysis/evidence/MCR-15-RESTORE.md). Promotion fixtures use supplied finishing orders. Both original pairs match 481 ticks, including 509 and 684 setup draws. Native restarts from earned B and H saves reached wins. Full natural save lifecycle remains open. |
| C8 | 40 course resources and 80 scheduled starts | Independent native sweep finished 40/40 with seven CPUs, maximum upgrades and 60000 tick cap. Course pairs in one persistent season are reported separately below. |
| C9 | Final league, DAT 35–39 | [Moon](../analysis/evidence/MCR-15-MOON.md). Independent pairs for all five. DAT 36–39 each use a single logged loader substitution on the DAT 35 roster. The original natural unlock is unverified. |
| C10 | Theme 5, all models and upgrade combinations | 1728 native setup checks. Prepared DAT 35–39 maximum motion error 1.78e−15 over each opening 481 ticks. Pads have instruction and contact tests. Long trajectories, falls and pad contacts in the original are open. |
| C11 | Both terminal policies | [Ending](../analysis/evidence/MCR-15-ENDING.md). Native scripted standings exercise winner and loss branches. 256 survivor masks check notice and film ordering. A prepared release winner presented all 2079 frames and returned to the menu. The first run caught a wrong header offset. Original full playback, sound and modal timing remain open. |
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

After correcting the ending header check, the full dev suite passed
259 tests and core passed 250. Both skipped six private inputs. The
historical vertex capture, late-grid pair, default and effect grids
and full-grid rematch were unavailable. The core preset disables the
full MSD check, which passed in dev. The earlier dev run skipped five
additional checks before the Unicorn package was on the Python path.
An earlier core audit failure identified stale generated evidence links.
Regeneration and both full reruns passed. The frontend coverage checker
verified 503 edges, including 62 still unobserved.

The final CTest reruns used the same preset commands with `-j3` and
the local Unicorn 2.1.4 module on `PYTHONPATH`. The unfiltered suite
uses the documented virtual environment directly. These CTest and
[desktop results](../analysis/evidence/MCR-15-SMOKE.md) are separate
from the readiness matrix.

The first draft at `6bbbe49` passed the 94-case unfiltered
`mcr.oracle-suite.v1` registry with `certified=true`. The expanded
registry requires 99 cases. Its five additions cover the Easy two-player
opening and the four prepared resource probes for DAT 36–39.
The complete run includes H1–H6, N1–N4, E1–E4 and Championship
launch, restore, Moon, local, finish, collections and rules rows.
Independent original pairs in those rows are additional to the eleven
standalone strict repeats. See the PR for the final SHA and outcome.

### Native endurance runs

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

Use a disposable profile and follow the [player instructions](../README.md).
Move the window to the secondary monitor. Check the visible surface and focus
when starting, pausing, resuming, finishing, canceling and re-entering.
Repeat after intentionally resizing or switching fullscreen where available.
Test distinct keys for each local driver, especially after a failed qualification.
Verify a promotion save by quitting mid-league and loading from a fresh process.
On the Moon check both the first race and the return to the same course five
races later. Check actual audio output, ranking graphics, the final film and
return to the menu on the target desktop.
