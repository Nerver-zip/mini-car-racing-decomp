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

**The definition of done in the frontend goal (section 13) is not met**, also
with the owner's reduced scope ([verdict](#verdict-on-goal-section-13)). The
native frontend covers the intro, main menu, drivers, options, local Single
Player and Multiplayer setup, car and course selection, garage, game menu and
Time Trial with pause, finish and ghost. Compared screens mostly differ from
the original only inside the mouse pointer. Seven rows of the
[gap register](FRONTEND-GAPS.md) are unfinished. Only Time Trial launches
racing, as required.

- Branch `mcr-frontend-reconstruction`, parent `mcr-11.2-spark-race-audio`
  (`e387112`). The head is the commit that last changed this file or a later
  one; the code described here is `2a56bf6`.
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
- Closing pass: pressed art of selector arrows and message boxes, list focus
  from pointer motion, `Controls` focus memory, original key captions, and the
  dropped last row of the HUD sprites.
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
| Animations compared as sampled sequences | 6 | 6 |
| Template controls exercised in the original | 157 | 212 (10 more static) |
| Template controls implemented natively | 140 | 212 (17 partial, 55 absent) |

Outside the 494 edges: 19 known original transitions missing natively and 22
SDL or race-viewer edges listed by hand. These lists are not completeness
proofs. See [transition](FRONTEND-TRANSITION-COVERAGE.md) and
[control](FRONTEND-CONTROL-COVERAGE.md) coverage.

## Measured remaining differences

| Where | Difference | Cause |
| --- | --- | --- |
| Pause at matched race ticks (FE-13) | 431 and 623 of 307,200 pixels over one level | Pointer 148/160, status-strip reconstruction 207, minimap marker 21/22, skid-mark edges 55/233 (inferred rasterisation), box 0/1 |
| Race audio (FE-13) | Crash, destruction and skid levels not recorded; no distance fading | Not measured |
| Time Trial ghost (FE-20) | Up to 13 pixels | Unverified |
| Finish box (FE-06) | 78 pixels | See the finish evidence |
| Options slide-in (FE-16) | 5 to 40 pixels in compared steps; step rate not established | Open |
| Car graphics Excellent (FE-24) | Car matched; ghost and debris not compared | Not captured |
| Undecodable save | Original offers Load, native does not | Native choice |

The finish box and ghost figures predate the HUD sprite height fix and were not
re-measured.

## Gap register reconciliation

| Status | Rows | Count |
| --- | --- | --- |
| Resolved | FE-19, FE-23 | 2 |
| Verified with bounded residuals | FE-01, FE-04, FE-05, FE-06, FE-07, FE-09, FE-10, FE-11, FE-12, FE-17, FE-18, FE-21, FE-22, FE-24 | 14 |
| Moved to later PR (whole row) | FE-14 | 1 |
| Open: unfinished | FE-02, FE-03, FE-08, FE-13, FE-15, FE-16, FE-20 | 7 |
| Blocked (whole row) | none | 0 |

FE-03, FE-10, FE-17, FE-18 and FE-21 also carry parts moved to later PRs.
FE-07, FE-11, FE-15 and FE-16 each carry one blocked sub-item.

### Blocked sub-items

| Item | Missing evidence | Attempted | Failure | Impact | Next step |
| --- | --- | --- | --- | --- | --- |
| FE-07 intro device offset | Audio-to-video offset and display scaling on a physical device | Private null-sink recording; owner listened | No instrument or physical capture available | Sync is judged by ear only | Record screen and line output on real hardware |
| FE-11 DirectSound | Mixing and resampling on a real device | Wine recording through a null sink | No real DirectSound device | Overlapping voices and 192 gain (5..8% in Wine) unconfirmed | Record on a Windows machine with the original |
| FE-16 step rate | Slide step rate (follows the display flip) | Frame captures under Xvfb | No vsync there | Native uses 16 ms per step | Capture the original on a vsynced display |
| M19 launcher language (FE-15) | German frontend text, art and captures | English launch observed in Wine; `StartUp.exe` strings (static) and the game's `/s:` handling read | The choice is made by a separate launcher (`StartUp.exe`, English or Deutsch) that passes `/s:0` or `/s:1`; honouring it needs every German text and picture reconstructed and compared | Native is English only; the stored language byte `+0x9` is kept but ignored | Owner decides whether German is in scope |

## Coverage matrix

Moved-out means network play, post-race and race turns, and controls only
those reach. Championship setup, garage and game menu before the race boundary
stay in scope. Edge classification is by screen and guard name.

| Dimension | In scope | Moved out | Total |
| --- | --- | --- | --- |
| Dialog templates matched | 20/21 | 6/12 | 26/33 |
| Controls exercised in the original | 135/135 | 22/77 | 157/212 |
| Controls implemented (partial / absent) | 128/135 (7 / 0) | 12/77 (10 / 55) | 140/212 |
| Behaviour edges observed | 284/378 | 32/116 | 316/494 |
| Edges static / inferred / unobserved | 39 / 50 / 5 | 13 / 14 / 57 | 52 / 64 / 62 |
| Edges with unit test or script | 256/378 | 30/116 | 286/494 |
| Known missing transitions | 1 (M19) | 18 | 19 |

Reference checkpoints (300 of 302) were not split.

## Verdict on goal section 13

**Section 13 is not met, even with the owner's scope reduction.**

- Frontend completeness: 89 in-scope edges rest on instructions or inference,
  FE-03 has uncaptured local cases and the launcher language selection is
  absent.
- Visual fidelity: garage tab pressed art (FE-08), two mid-slide panels
  (FE-16) and the ghost pixels (FE-20) are open; none of these has a
  justified bound. Ghost and debris at `Excellent` are not compared (FE-24).
- Behaviour and audio: crash, destruction and skid levels are unmeasured
  (FE-13).
- Reporting: rows are reconciled, but seven remain unfinished rather than
  resolved, bounded or blocked.

## Owner decisions (2026-11-29)

- Race audio uses the original volume law with no trim. Countdown and idle
  engine are measured against the original; crash, destruction and skid levels
  follow the instructions only, and distance fading is not implemented.
- The pause menu on the owner's compositor and the intro sound timing were
  reported as fine (by ear and eye, not instrument-measured).
- **Out of this pull request:** network play, Championship and the other racing
  modes, with the screens and transitions only they reach (network join, client
  lobby, ready, kick, chat and message boxes; post-race flow; turns after a
  race; championship saving). FE-14 and parts of FE-03, FE-10, FE-15,
  FE-17, FE-18 and FE-21 carry these to later pull requests.

## Test results

At `2a56bf6`, local builds with no desktop display available:

- `dev` `ctest`: 73/73, one local-capture test skipped.
- `core` `ctest`: 66/66, one skipped; the full intro decode runs in `dev`.
- Python tests: 197 run, 2 skipped. Documentation, audit, coverage, control
  inventory and diff checks pass.
- 63 frontend scenarios pass (15 minutes with the parallel runner); parity
  comparison 300 compared, 2 skipped.
- Native smoke test and both Wine runner smoke tests: pass.

Known test problems: two Time Trial scenarios failed once because the virtual X
server had died (cause unknown, not reproduced). Two ignored captures cited in
the [frontend investigation](../analysis/evidence/FRONTEND-INVESTIGATION.md)
(`frontend-main-panels`, 2026-11-27) are no longer on disk; which cleanup
removed them is unknown.

After that commit (car graphics `Excellent`, the kept pilot index and the M19
record), `dev` and `core` `ctest`, the Python tests and the document checks were
rerun, and only seven affected scenarios plus two temporary `Excellent` ghost
scenarios; all passed. The 63-scenario and parity runs were not repeated.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 -m unittest discover -s tests -p 'test_*.py'
python3 analysis/scripts/mcr-frontend-scenarios.py
python3 analysis/scripts/mcr_frontend_parity.py
```
