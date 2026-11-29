---
title: "Frontend completion report"
summary: "State of the frontend completion goal: corrections, comparison coverage, measured differences, test results, open and blocked items. The definition of done is not met."
category: tracking
status: current
tags:
  - frontend
  - report
---

# Frontend completion report (2026-11-29)

## Summary

**The definition of done in the frontend goal is not met.** The native frontend
covers the intro, main menu, drivers, options, local Single Player and
Multiplayer setup, car and course selection, garage, game menu and Time Trial
with pause, finish and ghost. Compared screens mostly differ from the original
only inside the mouse pointer. Network client screens, three network dialogs
and one empty template are not built, several rows of the
[gap register](FRONTEND-GAPS.md) remain open, and some behaviour has no
evidence from the original. Only Time Trial launches racing, as required.

- Branch `mcr-frontend-reconstruction`, parent `mcr-11.2-spark-race-audio`
  (`e387112`). The head is the commit that last changed this file or a later
  one; the code described here is `34b40d6`.
- Draft PR: <https://github.com/Nerver-zip/mini-car-racing-decomp/pull/19>
  (carries the comparison images).
- Reference: executable SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT
  SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English.

## Implemented corrections

- Intro: decoder output now identical to the original for all 3,650 frames;
  pacing, audio start, skip inputs and destination follow the original.
- Menus: keyboard navigation, release activation and pressed art, pointer
  responsiveness, menu sounds and volume law, slide-in panels.
- Drivers and profiles: original file layout (the original loads and rewrites a
  native-written file with no byte changed), separate Drivers highlight,
  empty-row, first-run and deletion behaviour.
- Selection: course previews and Random, car selector drawn through the race
  mesh pipeline, driver emblem and paint, local players, Versus and Fun
  options, garage economy, Load Championship.
- Time Trial: ghost car, per-model wheel spin, pause and finish box input, and
  fitting the race to a window of any size.
- QA: named scenarios, cached original comparisons, transition and control
  matrices, audio comparison, a parallel scenario runner, and a replay harness
  that cannot reach the caller's display.

## Comparison coverage

| Dimension | Covered | Denominator |
| --- | --- | --- |
| Reference checkpoints compared | 300 | 302 |
| Dialog templates composed and matched | 26 | 33 (3 on opaque controls only, 4 not built) |
| Behaviour edges observed in the original | 316 | 494 (52 static, 64 inferred, 62 unobserved) |
| Behaviour edges run by a unit test or scripted replay | 286 | 494 |
| Template controls exercised in the original | 157 | 212 (10 more static) |
| Template controls implemented natively | 140 | 212 (17 partial, 55 absent) |

Outside the 494 edges: 19 known original transitions missing natively and 22
SDL or race-viewer edges listed by hand. These lists are not completeness
proofs. See [transition](FRONTEND-TRANSITION-COVERAGE.md) and
[control](FRONTEND-CONTROL-COVERAGE.md) coverage.

## Measured remaining differences

| Where | Difference | Cause |
| --- | --- | --- |
| Race audio (FE-13) | Crash, destruction and skid levels not recorded; no distance fading | Countdown and idle engine now match; the earlier 15 dB gap was a native trim and linear volume bytes |
| Pause at matched race ticks (FE-13) | 835 and 669 of 307,200 pixels over one level, measured before the health-bar fix | The health-bar part was the native fill formula, now fixed; the rest is unverified; not re-measured |
| Time Trial ghost (FE-20) | Up to 13 pixels | Unverified |
| Finish box (FE-06) | 78 pixels | See the finish evidence |
| Options slide-in (FE-16) | 5 to 40 pixels in compared steps; step rate not established | Open |
| `Controls` focus after loading a profile (FE-02) | 6,463 pixels | Native keeps no such focus memory |
| Undecodable save | Original offers Load, native does not | Native choice |

## Gap register reconciliation

| State | Rows |
| --- | --- |
| Verified | FE-06, FE-19, FE-22 (pointer, owner report) |
| Verified with bounded residuals | FE-01, FE-02, FE-04, FE-05, FE-08, FE-09, FE-17 |
| Verified by owner report | FE-07 (bounded residuals), FE-23 |
| Needs network play (in part) | FE-03, FE-10, FE-15, FE-18, FE-21 |
| Needs championship or Versus racing (in part) | FE-03, FE-10, FE-14 |
| Needs physical hardware (in part) | FE-07, FE-11 (DirectSound device), FE-16 (step rate) |
| Unfinished work, no blocker (alone or in part) | FE-03, FE-11, FE-12, FE-14, FE-15, FE-16, FE-18, FE-20, FE-21 |

A row can appear under several needs. The static-only results of the latest
batch were then observed on the running original (2026-11-29, state injection
where noted): 196/197, the 196 stop on leaving, emblem hover sound, emblem
storing after options `Cancel` (Championship, Fun), the Moon picture, sliding
panels and the garage upgrade, sale, swap and full-slot cases. Two native
differences were corrected (list rows and combo values on sliding panels; the
line after the purchase that fills Jumpjets/Nitro). The 197 stop still lacks an
observation of
the original.

Each row of the register carries the detail and the next step.

## Owner decisions (2026-11-29)

- Race audio uses the original volume law with no trim. Countdown and idle
  engine are measured against the original; crash, destruction and skid levels
  follow the instructions only, and distance fading is not implemented.
- The pause menu on the owner's compositor and the intro sound timing were
  reported as fine (by ear and eye, not instrument-measured).
- **Out of this pull request:** network play, Championship and the other racing
  modes, with the screens and transitions only they reach (network join, client
  lobby, ready, kick, chat and message boxes; post-race flow; turns after a
  race; championship saving). Rows FE-03, FE-10, FE-14, and parts of FE-15,
  FE-17, FE-18 and FE-21 carry these to later pull requests.

## Test results

At `34b40d6`, local builds with no desktop display available:

- `dev` `ctest`: 73/73, one local-capture test skipped.
- `core` `ctest`: 66/66 run, one skipped; the full intro decode is disabled in
  this preset and runs in `dev`.
- Python tests: 197 run, 2 skipped. Documentation, audit, coverage, control
  inventory and diff checks pass.
- 61 frontend scenarios pass (19 minutes with the parallel runner); parity
  comparison 300 compared, 2 skipped.
- Native smoke test and both Wine runner smoke tests: pass.

The later static batch (menu sounds, emblem storing, Moon picture, panel
statics) was checked with `dev` and `core` `ctest` (one new compose test fixed
and re-run alone afterwards), the Python tests and 11 affected scenarios; the
full scenario set and parity comparison were not repeated.

After the 2026-11-29 observations and the two corrections: `dev` `ctest` 73/73
(one local-capture test skipped), `core` `ctest` without failures, 197 Python
tests (2 skipped), and 15 garage, panel and multiplayer scenarios. One of them,
`frontend-garage-hover`, failed once to redraw while other tests ran and passed
alone.

Known test problems: two Time Trial scenarios failed once because the virtual X
server had died (cause unknown, not reproduced). Two ignored captures cited in
the [frontend investigation](../analysis/evidence/FRONTEND-INVESTIGATION.md)
(`frontend-main-panels`, 2026-11-27) are no longer on disk; which cleanup
removed them is unknown.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 -m unittest discover -s tests -p 'test_*.py'
python3 analysis/scripts/mcr-frontend-scenarios.py
python3 analysis/scripts/mcr_frontend_parity.py
```
