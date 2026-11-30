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
| Race audio (FE-13) | Native mix about 15 dB quieter | Found: a provisional 0.10 trim and linear volume bytes (D-14); the original uses its volume table with no trim. A fix waits for the owner's approval |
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
| Needs the owner | FE-07 (also hardware), FE-13 (race level decision), FE-23 |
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

## Blocked on the owner

| Item | Missing evidence | Tried | Impact | Next step |
| --- | --- | --- | --- | --- |
| Pause box response on the owner's compositor (FE-23) | A check on that desktop | A resized window on a private X display places both correctly | Mouse smoothness unconfirmed | Owner pauses a race |
| Intro audio/video offset (FE-07) | A recording of a real screen and speakers | Headless timing and recorded soundtrack; recorder start latency varies | Sync unmeasured | Owner listens, or records both |
| Race loudness (FE-13) | A decision: matching the original raises race volume that was earlier tuned by ear (one-shots about 20 dB, idle engine 15 dB) | Recovered the law from the instructions; with it an idle race records within 0.1 dB of the original. Kept on the unpushed local branch `mcr-race-volume` | Race stays much quieter than the original | Owner listens and decides; distance attenuation and non-idle levels are still unmeasured |

Network client screens (session join, client lobby, ready, kick, chat, message
boxes) are also blocked, by scope:

- Missing: native screens and transitions that the original reaches only after
  finding or joining a peer.
- Tried: the original's screens were captured headlessly with native
  DirectPlay; native has the session list and host-only lobby, which need no
  peer.
- Failure: reaching the rest natively needs working network play or a
  simulated peer. The goal forbids implementing multiplayer and forbids
  "fake multiplayer".
- Impact: most of the unobserved or missing edges and several absent controls.
- Next step: the owner decides whether network play comes into scope, or
  allows a clearly labelled diagnostic route like the post-race screens.

Everything else open is unfinished work, not a blocker.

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
