---
title: "Project handoff"
summary: "Playable modes, evidence limits, local verification and where to begin Championship work."
category: handoff
status: current
tags:
  - handoff
  - current-state
  - agents
---

# Project handoff

**Championship is next.** The English frontend has routes for setup, saved
entries, buying a car, the garage and results. Race execution and progression
are still open. The latest playable milestone is single-human Versus with
native CPU drivers, merged in PR #25.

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
| Fun | Solo Deathmatch, Capture the Flag and Keep the Flag on 11 selectable worlds. The ordinary setup creates no CPU opponents. | [Eligibility](../analysis/evidence/MCR-14-MODES.md#fun-modes-and-cpu-eligibility), [combat and equipment](../analysis/evidence/MCR-13-PARITY-MATRIX.md) |

Split-screen and network race execution, full Championship saves,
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

1. Follow the [existing cases](../tests/app/navigation/championship.cpp)
   through [setup](../src/app/frontend/setup_actions.cpp),
   [garage](../src/app/frontend/garage_actions.cpp) and
   [race navigation](../src/app/frontend/race_actions.cpp).
   [SavedChampionship](../include/mcr/app/frontend_state.hpp) describes
   the fields available today. Starting Championship from the game
   menu returns `launch_unsupported_championship`. The course selector
   shares this effect for unsupported rosters. [Menu events](../src/app/frontend/events.cpp)
   currently launch Time Trial, Versus or Fun.
2. Trace one original entry through the first race and the return to the
   menu. Record what survives cancel, restart and finish. Establish the
   participant order, economy, grid, points, qualification and save timing
   from the pinned build before sharing any Versus rules.
3. Use [RaceSession](../include/mcr/app/race_session.hpp) for state that
   crosses the menu boundary. Keep per-tick rules in
   [simulation](../src/simulation/) and cover them with [headless tests](../tests/).
   The [existing session tests](../tests/app/race_session_test.cpp) exercise
   a complete round trip without a window or game data.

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
- For Fun cancellation, use the [native Fun smoke test](../analysis/scripts/mcr-fun-frontend-smoke.py)
  on a private display. It follows results and overall rating back to the
  track selector. The historical [Fun tracks scenario](../analysis/qa_harness/scenarios/frontend-parity-fun-tracks.json)
  expects the selector immediately after cancellation.
- For Versus, use the [native Versus smoke test](../analysis/scripts/mcr-versus-frontend-smoke.py)
  on a private display. The [older Versus and Fun scenario](../analysis/qa_harness/scenarios/frontend-parity-versus-fun.json)
  expects an unavailable-mode notice where Versus now starts a race.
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
