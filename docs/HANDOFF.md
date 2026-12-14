---
title: "Project handoff"
summary: "Playable modes, evidence limits, local verification and Championship integration."
category: handoff
status: current
tags:
  - handoff
  - current-state
  - agents
---

# Project handoff

**Offline Championship is in integration.** The campaign uses the circuit
simulation and results shared with Versus. Evidence for individual stages
varies. The [goal report](MCR-15-CHAMPIONSHIP-REPORT.md) separates the
80-race keyboard pilot runs from route tests with prepared placings.
The [native desktop seasons](../analysis/evidence/MCR-15-SMOKE.md#complete-native-desktop-seasons)
reached the title film and returned to the menu in Single Player and
two-player Easy. Both used recorded controls. The release menu also loaded
an earned Moon checkpoint. The [two-output window check](../analysis/evidence/MCR-15-WINDOW-LIFECYCLE.md#two-virtual-wayland-outputs)
used private Sway displays. Physical multi-monitor testing is still open.
Three [uninterrupted Easy campaigns](../analysis/evidence/MCR-15-SEASONS.md#full-season-comparisons)
matched the original over 240 races under the circuit comparison policy.
Solo and two-player victories returned to the frontend after film 359.
When both local drivers lost, each received a notice and the film was
skipped. [Race 40 on three-player Medium](../analysis/evidence/MCR-15-BOUNDARIES.md#divergence-on-the-original-three-player-medium-route)
identified a Swarmer constructor rounding defect. The corrected
replay matches all 60,000 recorded updates with maximum motion error
`4.441e-16` and exact discrete fields. The follow-up three-player
observation matched 68 settlements before the harness capped race 69.
The [owner-immunity correction](../analysis/evidence/MCR-15-BOUNDARIES.md#owner-immunity-after-the-shooter-is-destroyed)
matched the recorded race-69 motion through the first differing hit.
The full corrected original campaign and strict repeat remain open. The
[release desktop replays](../analysis/evidence/MCR-15-SMOKE.md#release-80-race-desktop-rechecks)
completed 80 races each in solo Easy and three-player Medium. The local
replay continued with one driver after race 70. The
[local preset results](MCR-15-CHAMPIONSHIP-REPORT.md#local-validation)
include a targeted retest for the docs fixture in both presets. The
[combined worktree certification](MCR-15-CHAMPIONSHIP-REPORT.md#combined-worktree-certification)
passed all 148 cases. Certification on the eventual PR head remains
outstanding.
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

Network play, multi-human Versus and Fun,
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

- [CI](CI.md#seeded-versus-regression) includes a focused asset-free
  regression for seeded CPU input and respawn. Draft PRs skip remote CI.
- For covered simulation state, follow the [oracle procedure](QA-HARNESS.md#differential-state-oracle).
  Use verified local originals when only C++ changes. Recapture when the
  protocol, inputs or shim change. The [opponent handoff](QA-OPPONENT-READINESS.md)
  needs the [unfiltered suite](QA-HARNESS.md#run-a-comparison-suite) on
  the candidate commit with `certified=true`, including strict repeats.
- On a private display, run the [Fun tracks scenario](../analysis/qa_harness/scenarios/frontend-parity-fun-tracks.json)
  to check that cancelling a solo race shows results and overall rating
  before returning to the selector. The [Versus and Fun scenario](../analysis/qa_harness/scenarios/frontend-parity-versus-fun.json)
  checks that cancelling Versus returns directly to the selector.
  Both use the [native scenario runner](../analysis/scripts/mcr-frontend-scenario.py).
- Report skips separately. The historical `native-race-projection-local-capture`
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
