---
title: "Frontend completion report"
summary: "State of the frontend completion goal: corrections, comparison coverage, measured differences, test results and blocked items, with the verdict on the definition of done."
category: tracking
status: current
tags:
  - frontend
  - report
---

# Frontend completion report (2026-11-30)

## Summary

**Ready for review under the owner acceptance of 2026-12-02**
([acceptance](#owner-acceptance-for-review-2026-12-02)). Exhaustive fidelity
remains unproven as detailed in the report. The nine sampled drift-smoke
pixels have been corrected. The
native frontend covers the intro, main menu, drivers, options, local Single
Player and Multiplayer setup, car and course selection, garage, game menu and
Time Trial with pause, finish and ghost. Compared screens mostly differ from
the original only inside the mouse pointer or an animated preview. No row of
the [gap register](FRONTEND-GAPS.md) is open. Only Time Trial launches racing,
as required.

- Branch `mcr-frontend-reconstruction`, parent `mcr-11.2-spark-race-audio`
  (`e387112`). The code described is the commit that last changed this file; the
  fidelity corrections below were made on top of `3c591ba`.
  The draft PR images predate the closing passes.
- Draft PR: <https://github.com/Nerver-zip/mini-car-racing-decomp/pull/19>
  (carries the comparison images).
- Reference: executable SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT
  SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English.

## Implemented corrections

- First-run arrival after the natural intro was captured in original and native;
  the frames differ only in 182 pointer pixels.
- Intro: decoder output now identical to the original for all 3,650 frames;
  pacing, audio start, skip inputs and destination follow the original.
  After the first frame, losing and regaining focus ends the intro; a private
  X11 test verifies the native path. The original activation path is static
  evidence only, and initial SDL focus events are ignored.
  A subsequent natural headless run presented all 3,650 frames without drops
  and ended at 182.457 seconds.
- Menus: keyboard navigation, release activation and pressed art, pointer
  responsiveness, menu sounds and volume law, slide-in panels.
- Empty first-run bindings: observed unchanged `Cancel`, `Default`,
  changed-binding confirmation, `Escape` and return; corrected configuration and prompt
  focus. All 21 Cancel/Default and 10 Escape checkpoints match outside the pointer area. The
  original walk ended with Wine status 1 after the scripted forced quit.
- First-driver prompt: the underlying `Done!` focus is restored after an
  empty name, reducing the sampled difference from 2,668 to 171 pointer pixels;
  the scenario checks that button region against its startup state.
- Full driver list: no initial selection with eight drivers; New, Controls and
  Delete respect the full/no-selection state, with eight original comparisons.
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
- Second closing pass: the picker keeps a stored pilot on an empty record,
  function keys are ignored by a binding capture, a capturing button stays
  recessed, `Buy`/`Sell` lost their invented pressed art, the name editor
  travels as the original does, the game menu keeps its focus after `No`, and a
  dimmed `Buy car` carries to the next player's selector.
- Third closing pass: empty and code page 1252 driver names behave as
  observed, wheel spin and steering are composed into the wheel matrices (ghost
  wheel pixels gone), and positional race one-shots fade with distance.
- Final pass: focus restored after `No` in the exit box on every screen, kept
  on the opening button after `Yes` in `Cancel changes?`, kept when the
  configuration follows a new driver's name, and the minimap marker placed by
  the original's formula.
- QA: edge walks replayed on the original and compared automatically
  (`mcr_frontend_walk_original.py`), named scenarios, cached original comparisons, transition and control
  matrices, audio comparison, a parallel scenario runner, and a replay harness
  that cannot reach the caller's display.

- Fidelity pass: skid marks keep the pre-contact wheel pose and the stored
  raster point; respawn shadow pose, destruction-sprite masking, starting-lamp
  sprites, status strip and health frames, `False Start!` blink and the marker of
  a destroyed car now follow the original
  ([car graphics](../analysis/evidence/FRONTEND-CAR-GRAPHICS.md#remaining-time-trial-pixels-recovered-2026-11-30),
  [skid marks](../analysis/evidence/FRONTEND-RACE-BOXES.md#skid-mark-causes-established-2026-11-30)).
- Binding changes for new and first-run drivers were observed through the QA
  `dinput.dll` shim and match
  ([local edges](../analysis/evidence/FRONTEND-LOCAL-EDGES.md#binding-changes-for-new-and-first-run-drivers-2026-11-30)).

## Comparison coverage

| Dimension | Covered | Denominator |
| --- | --- | --- |
| Reference checkpoints compared | 311 | 313 |
| Dialog templates composed and matched | 26 | 33 (3 on opaque controls only, 4 not built) |
| Behaviour edges observed in the original | 412 | 501 (14 static, 14 inferred, 61 unobserved) |
| Behaviour edges run by a unit test or scripted replay | 357 | 501 |
| Animations compared as sampled sequences | 6 | 6 |
| Template controls exercised in the original | 157 | 212 (10 more static) |
| Template controls implemented natively | 145 | 212 (12 partial, 55 absent) |

Outside the 501 edges: 19 known original transitions missing natively and 22
SDL or race-viewer edges listed by hand. These lists are not completeness
proofs. See [transition](FRONTEND-TRANSITION-COVERAGE.md) and
[control](FRONTEND-CONTROL-COVERAGE.md) coverage.

The `exit_over_setup` reference uses emblem 9. The older native scenario
used a never-selected emblem and hint, producing a 0.64% mismatch. Fitting
the profile emblem against all 13 possible values and rerunning
`frontend-parity-exit-setup` reduced it to 0.06% (dialog region 0.0%).
This aligns comparison state; it is not a change to game rendering.

## Measured remaining differences

| Where | Difference | Cause |
| --- | --- | --- |
| Pause at matched race ticks (FE-13) | 187 and 160 of 307,200 pixels over one level, all inside the pointer box (321..340 x 241..264); skid-mark pixels identical | Animated pointer phase |
| Finish box (FE-06) | Box region 0; 308 over one level: 144 fading skid-mark pixels (at most 11 levels), the rest the pointer | Mark lifetimes are `3600 + floor(600 r / 32767)` with `r` from the original's shared random stream, which native does not reproduce; fade alpha differs by that draw |
| Time Trial false start, race 1, 19 ticks 30..510 (FE-24) | 0 differing post-HUD pixels at the default setting; pre-HUD frames at both settings differ only by the banner (1,849), which that capture stage lacks | None |
| Time Trial ghost, race 2 (FE-20) | 0 pixels at the sampled ticks, `Excellent` | None |
| Left-turn drift, both settings (FE-24) | Car box (120x120), pixels over 8 levels at ticks 0, 119, 180, 240, 359: 0, 0, 0, 0, 0 (previously 0, 0, 0, 8, 1). Outside it, lamp discs the replay tool does not draw (no session) | Inclusive visibility endpoints corrected; [evidence and limits](../analysis/evidence/FRONTEND-CAR-GRAPHICS.md#drift-smoke-cause-2026-11-30). Other courses and models remain unverified. |
| Off-road dust drive, course 8 (`c8_offroad_dust`, new capture, default setting) | 0 pixels over 8 levels at the 18 sampled ticks after tick 0 (previous native on the same capture: up to 238); tick 0: 388 pixels, the four start lamps | Lamps are not drawn by the replay tool (no session). The tick 1736 frame needed a direct viewer run: the harness 120 s limit expired once the machine was busy |
| Race audio (FE-13) | Barrier 0.825 original, 0.801/0.809 native (-0.26/-0.17 dB); crash mix -1.2..+2.4 dB; destruction within 0.8 dB except the respawn window (-7.0, +0.2, -2.1 dB across recordings); skid requests identical | Inferred: recording tempo and timing extrapolation |
| Slide-in (FE-16) | Options 5 to 40 pixels, name editor 35 to 76, `Controls` 21 to 164; step rate not established | Native rebuilds the panel by keying out the tinted scene (measured for editor and `Controls`) |
| Undecodable save | Original offers Load, native does not | Native choice |

The audio, slide-in and menu figures were not re-measured in the fidelity pass.

## Gap register reconciliation

| Status | Rows | Count |
| --- | --- | --- |
| Resolved | FE-19, FE-23 | 2 |
| Verified with bounded residuals | FE-01, FE-02, FE-03, FE-04, FE-05, FE-06, FE-07, FE-08, FE-09, FE-10, FE-11, FE-12, FE-13, FE-15, FE-16, FE-17, FE-18, FE-20, FE-21, FE-22, FE-24 | 21 |
| Moved to later PR (whole row) | FE-14 | 1 |
| Open: unfinished | none | 0 |
| Blocked (whole row) | none | 0 |

FE-03, FE-10, FE-17, FE-18 and FE-21 also carry parts moved to later PRs.
The coverage figures below were recounted after the final pass.
FE-07, FE-11, FE-16 and FE-15 each carry one blocked sub-item.

### Blocked sub-items

| Item | Missing evidence | Attempted | Failure | Impact | Next step |
| --- | --- | --- | --- | --- | --- |
| FE-07 intro device offset | Audio-to-video offset and display scaling on a physical device | Private null-sink recording; owner listened | No instrument or physical capture available | Sync is judged by ear only | Record screen and line output on real hardware |
| FE-11 DirectSound | Mixing and resampling on a real device | Wine recording through a null sink | No real DirectSound device | Overlapping voices and 192 gain (5..8% in Wine) unconfirmed | Record on a Windows machine with the original |
| FE-16 step rate | Slide step rate (follows the display flip) | Frame captures under Xvfb | No vsync there | Native uses 16 ms per step | Capture the original on a vsynced display |
| Native unsupported-mode notice, 4 edges (FE-15) | An original counterpart | Championship `Start` walked on the original | The original starts the race; the box is native only | Native-defined behaviour | Remove with the race backend (later PR) |

## Coverage matrix

Moved-out means network play, post-race and race turns, and controls only
those reach. Championship setup, garage and game menu before the race boundary
stay in scope. Edge classification is by screen and guard name.

| Dimension | In scope | Moved out | Total |
| --- | --- | --- | --- |
| Dialog templates matched | 20/21 | 6/12 | 26/33 |
| Controls exercised in the original | 135/135 | 22/77 | 157/212 |
| Controls implemented (partial / absent) | 133/135 (2 / 0) | 12/77 (10 / 55) | 145/212 |
| Behaviour edges observed | 381/385 | 31/116 | 412/501 |
| Edges static / inferred / unobserved | 0 / 0 / 4 | 14 / 14 / 57 | 14 / 14 / 61 |
| Edges with unit test or script | 327/385 | 30/116 | 357/501 |
| Known missing transitions | 0 | 19 (M19 German by owner decision) | 19 |

Reference checkpoints (311 of 313) were not split; 300 were compared before
the full-driver correction, eight after it, and three numeric-binding frames later.

## Owner acceptance for review (2026-12-02)

The owner asked to close obvious critical issues and consider the delivery
ready without exact measurements in every area; serious instrumented audio
measurement is not required. Under that acceptance, the in-scope frontend
and Time Trial are ready for review based on the passing scenarios, original
comparisons and owner feedback. The residuals and deferred modes below remain
documented; no claim is made that every pixel, timing or device has been
proved identical. This PR is stacked on the still-open PR #18.

## Verdict on goal section 13

The nine sampled smoke pixels are corrected in Good and Excellent, with the
new boundary regression and cached visual comparisons. The overall section 13
claim of exhaustive fidelity remains unproven. Under the owner acceptance above,
instrumented device audio and exact vsynced timing are not required for review;
some other behaviour was explicitly deferred to later pull requests.

Limits the owner should know:

- The sampled drift-smoke pixels now match. The smoke gate phase was compared in
  green-start replays; the interactive countdown count is not verified.
  Only the sampled courses, models and ticks were
  compared; other health levels use decoded frames but were not re-captured.
- Dust, smoke and skid emission now use the pre-contact wheel pose; the course 8
  dust drive was re-compared, the other dust themes were not.
- The `False Start!` blink edge tick lies between the sampled ticks.
- Four of 385 in-scope behaviour edges exist only natively.
- Device audio, DirectSound mixing and vsynced slide timing need real
  hardware.
- The two in-scope controls marked partial stop at excluded behaviour:
  Multiplayer `Ok` with TCP/IP, and Championship `Start`.
- Several results rest on the owner's report rather than instruments: pause
  menu, intro sound timing, car preview smoothness, finish-box engine sound.
- Several observations used injected state (including `Q`/`W` supplied through
  the DirectInput shim), and a native choice remains for a save it cannot decode.

## Owner decisions (2026-11-29)

- Race audio uses the original volume law with no trim. Countdown and idle
  engine are measured against the original; crash, destruction and skid levels
  were later recorded (see FE-13); distance fading was implemented afterwards.
- The pause menu on the owner's compositor and the intro sound timing were
  reported as fine (by ear and eye, not instrument-measured).
- **Out of this pull request:** German (the launcher language choice, M19,
  decided 2026-11-30), network play, Championship and the other racing
  modes, with the screens and transitions only they reach (network join, client
  lobby, ready, kick, chat and message boxes; post-race flow; turns after a
  race; championship saving). FE-14 and parts of FE-03, FE-10, FE-15,
  FE-17, FE-18 and FE-21 carry these to later pull requests.

## Test results

On 2026-12-02, the 43 scenarios referenced by the visual manifest were
run against `6627f27`: all passed (two race scenarios serial, two other jobs,
19.5 minutes). The resulting comparison has 308 entries and two skipped
Championship race entries; every compared capture records executable SHA-256
`51520201d9dc6c8b413571817b1f04e84e25aac8cf24b95c1858c41e93f6137f`.
A first attempt with four jobs had startup timeouts under load and was stopped;
it does not contribute captures to this result.


On 2026-12-02 after the visibility-boundary correction: `dev` built and
ran 72 tests successfully with one local-capture test skipped; `core` built
and ran 65 successfully with that capture test skipped and the intro decode
disabled in this preset. Python: 200 tests, two skipped (including the scenario checkpoint tests). Documentation,
preservation audit and `git diff --check` passed. The `release` preset built
with warnings in existing test sources. The sampled Good and Excellent
left-turn comparisons and the new boundary regression passed. These results
do not replace the earlier full frontend scenario run or establish other
courses and models.

The final `release` build also passed `frontend-profile-empty-name` with
the button-region regression and `frontend-parity-menus`, including deletion
of the last driver. Both `dev` and `core` suites above were rerun after
the final focus adjustment.

The `frontend-time-trial-cycles` scenario also passed against the rebuilt
`release` executable under private Xvfb: seven Esc/Quit returns and one
finish across courses 0, 5 and 10, with the recorded same-course frame pairs
identical. An initial release run failed because its fixed six-second wait
allowed the second scripted race to finish before Esc. The scenario now waits
for a complete tick-480 race capture and for each race-box-open event before
proceeding; it still sends the real Esc key and exercises the real menu.
The first invocation without Xvfb was rejected by the isolation guard.


After the drift-smoke correction: `dev` `ctest` 73/73 (one local-capture test
skipped), `core` 66/66 (one disabled, one skipped), 197 Python tests (2
skipped), documentation, audit, transition coverage, control inventory and diff
checks pass. The earlier results below predate it.

On the fidelity pass, local builds with no desktop display available:

- `dev` `ctest`: 73/73, one local-capture test skipped.
- `core` `ctest`: 66/66, two not run (one disabled, one skipped).
- Python tests: 197 run, 2 skipped. Documentation, audit, transition coverage,
  control inventory and diff checks pass.
- The full frontend scenario set and parity comparison were not rerun in this
  pass (last results at `28cec9c`: 83 pass; 300 compared, 2 skipped). Rerun:
  `frontend-edges-drivers`, `frontend-edges-first-run`, `frontend-race-box-input`,
  `frontend-time-trial-finish`, the ghost/destruction scenario at both settings.

Known test problem from the earlier pass: two Time Trial scenarios failed once
because the virtual X server had died (cause unknown, not reproduced). Two
ignored captures cited in the
[frontend investigation](../analysis/evidence/FRONTEND-INVESTIGATION.md)
(`frontend-main-panels`, 2026-11-27) are no longer on disk.

On 2026-12-02, the complete native frontend battery at `c4b20db` passed
85 scenarios, with 11 race scenarios serialized and two other jobs in
parallel (34.1 minutes). This run predates the success-marker change below;
it establishes scenario results, not newly certified comparison captures.

Cached native comparisons require a `success.json` marker written after all
scenario checks and process cleanup finish. The marker binds the scenario
metadata and captures to SHA-256 hashes; incomplete, older unmarked, or
modified runs are skipped. The recorded scenario must also equal the current
scenario definition, so editing steps or environment invalidates old captures.
Rerun the named scenario to refresh such a cache. The earlier 300 reachable entries had matching intact captures after this check
(2026-12-02); eight full-driver comparisons were added later.
After regenerating the 41 referenced scenarios with the marker-enabled runner
(39 passed in 10.3 minutes with four parallel jobs and two races serial), the
comparison produced 300 entries and skipped two Championship race entries.
The four diagnostic network race/status panels have 66.65–70.02% full-frame
mismatch; their sampled controls differ by at most 0.3%. The exit-over-course
frame initially differed by 8.30% because the native scenario selected course
25 while the original selected course 28. The new `frontend-parity-exit-course`
scenario selects course 28. It differs by 0.79% with preview phase 52 and 0.10%
with phase 200, fitted to the visible original preview. Phase differences are
accepted by the owner; these comparisons do not establish timing parity. The
network figures do not establish parity for those diagnostic frames.

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 -m unittest discover -s tests -p 'test_*.py'
python3 analysis/scripts/mcr-frontend-scenarios.py
python3 analysis/scripts/mcr_frontend_parity.py
# Wine, headless; NAME=<scenario output directory>
python3 analysis/scripts/mcr_frontend_walk_original.py split=<dir>
```
