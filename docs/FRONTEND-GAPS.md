---
title: "Frontend completion gap register"
summary: "Prioritized work queue for original frontend behavior, visual parity, audio, and repeatable comparisons."
category: tracking
status: in-progress
tags:
  - frontend
  - parity
  - tracking
---

# Frontend completion gap register

This is the active remediation queue. The reference is the English launcher
selection on executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The [state graph](FRONTEND-STATE-GRAPH.md) retains individual observed and
unexplored transitions. [Frontend evidence](../analysis/evidence/FRONTEND-INVESTIGATION.md)
contains capture provenance. A row is not verified merely because a screen
exists in native code.

| ID | Screen or transition; component | Original and current native difference | Suspected cause / required correction | Evidence and verification | Status |
| --- | --- | --- | --- | --- | --- |
| FE-01 | Startup; fresh profile | With a profile file that has no driver, native opens the first-run prompt and saves the new driver; the original English first start from the intro has not been captured. | Capture the original fresh-profile arrival and compare. | `frontend-profile-first-run` scenario; [profile format](../formats/ASPHALT-DUELL-PROFILE.md). | unverified |
| FE-02 | Drivers; profile and bindings | Native reads and writes the original layout: drivers, per-driver bindings, pilot, options, course records. Races honour the four direction keys only; weapon and extra bindings, name length limit and header bytes `+0x8`/`+0xf` are open. | Verify control dispatch and name limits; load a native-written profile in the original. | [Profile format](../formats/ASPHALT-DUELL-PROFILE.md), profile tests. | unverified |
| FE-03 | Single Player and Multiplayer; routes | Versus and Fun-mode options, the car selector (all eight cars, any affordable purchase) and the game-menu Upgrade, Select car, Controls, Options and Quit routes follow the observed behaviour for one local player. A second local player and race Start from a local-mode menu are unobserved and unimplemented. Fun and split-screen Championship selector/menu cases are inferred from Versus and single player. Network dialogs are blocked: Wine DirectPlay stops before any of them. | Capture the remaining edges. Network dialogs need a working DirectPlay (native DLLs or Windows), a runtime change that needs owner approval. | [Multiplayer routes](../analysis/evidence/FRONTEND-MULTIPLAYER-ROUTES.md), [garage routes](../analysis/evidence/FRONTEND-GARAGE-ROUTES.md), `frontend-parity-versus-fun`, `frontend-parity-garage-menu`. | unexplored |
| FE-04 | Vehicle selector; selection and preview | The preview was drawn from underneath (the software depth sense was inverted for the picker); fixed. Placement follows the original draw and loader (control offset, origin, re-centring): Micro and Streetcruiser fit at zero pixel offset with matching livery. Rotation (40 degrees per second from 90) matches. The original face light is applied; at fitted angles five selector checkpoints differ in 0.06 to 0.14% of the frame (rows 0 to 2; wheels, edges and pointer). All eight models agree in geometry and livery, with 4 to 13% of car pixels differing at fitted angles (one capture 25%). The paint choice for other players is unverified. | Explain the wheel and edge residual. | English selector captures; angle-sweep comparison (local); [picker evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md). | divergent |
| FE-05 | Course selector; selection and preview | Preview cadence, reverse and restarts follow the original formula and Random draws any of the 35 courses; 44 sampled original frames across both runs match native states exactly. The RNG seed, Championship or locked-course Random and the courses not sampled are unverified. | Sample the remaining courses and trace the seed. | [Preview timing](../analysis/evidence/FRONTEND-PREVIEW-TIMING.md), `course_league_a` comparison. | unverified |
| FE-06 | Time Trial; completion and return | Finish box, record update, restart and return to the course selector are implemented and replayed; the box matches except 78 pixels. | Verify repeated sessions and the finish-box engine sound by ear. | [Finish evidence](../analysis/evidence/FRONTEND-TIME-TRIAL-FINISH.md), `frontend-time-trial-finish`. | verified |
| FE-07 | Intro; visual, timing and audio | Native decodes every frame identically to the original routines (3,650 frames, RGB565 masks) after a scan-order and zero-coefficient fix. Recorded intro audio is DAT 358 at the original volume law (measured at 100 and 50). Frame pacing, audio/video synchronization, skip input handling, physical-display scaling and the fresh-profile destination are not matched. | Compare audio/video timing; capture the English fresh-profile arrival. | [Intro evidence](../analysis/evidence/FRONTEND-INTRO-DECODER.md), [audio note](../analysis/evidence/FRONTEND-AUDIO.md), `mcr_frontend_audio_compare.py`, `mcr_msd_oracle.py`, `msd-local-asset`. | unverified |
| FE-08 | Main; buttons, frame and pointer | With the pointer frame fixed the native main menu equals the capture in all 307,200 pixels. Pressed state and uncaptured hover states remain open. | Capture pressed and hover states. | `main_menu` comparison, `frontend-pointer`. | unverified |
| FE-09 | Drivers and picker; list and frame | Captured states differ only in the pointer (0.04..0.06%). States with several drivers are not compared. | Capture multi-driver lists. | `drivers`, `driver_picker` comparisons. | unverified |
| FE-10 | Dialogs and setup screens; composition | 20 of 33 templates match their captures apart from animation; 3 are partial or unreachable and 10 are not built (seven network screens, qualification and new league; one template is empty). The animated pointer (DAT 139) is reproduced; cached parity frames leave it out. | Capture the missing templates and compose them. | [Dialog specification](../formats/ASPHALT-DUELL-DIALOGS.md), parity report. | missing |
| FE-11 | Menu audio and effects | The original has no menu music. IDs 192/193/194 match in order, pan and gain in recorded output at volumes 100 and 50 (192 within 8%); the volume law and slider release order are recovered. Garage 194/195, championship screens, overlapping-voice mixing and a real DirectSound device remain unverified. | Trace and record the remaining screens; compare slider drag and keys. | [Audio note](../analysis/evidence/FRONTEND-AUDIO.md), `frontend-menu-sounds`, `mcr_frontend_audio_compare.py`. | unverified |
| FE-12 | Frontend differential QA | Named scenarios with state and sound checkpoints, cached original comparisons, regional metrics and triptychs exist. A recorded-audio comparison covers the intro and main/Options sounds. Frame sequences are not compared. | Add sequence comparison for animations and audio of other screens. | `mcr-frontend-scenario.py`, `mcr_frontend_parity.py`. | unverified |
| FE-13 | Pause, race and return | Pause box matches. The status strip differs by at most one RGB565 level in all but about 160 pixels; start lamps and clock differ only because the two frames were paused at different race times. Three cancel/re-entry cycles, including a course change, start from a clean countdown. Race audio is suspended while paused (not compared by ear). | Compare a phase-matched pause and record audio across cancel/re-entry. | `time_trial_pause`, `time_trial_race`; `frontend-time-trial-repeat`. | unverified |
| FE-14 | Other-mode backend boundary | Native stops Championship Start at an explicit notice; frontend paths and preservation of setup state are incomplete. | Complete original frontend routes and keep mode gameplay unsupported without fabricating results. | Championship route graph and selector captures. | divergent |
| FE-15 | Frontend coverage | Template controls now have a reproducible denominator of 212: 133/212 exercised in the original, 109/212 implemented natively, 18/212 partial, 85/212 absent. State-dependent and keyboard edges are still not an exhaustive denominator; fresh and populated profiles differ. | Exercise unobserved controls; enumerate reachable states and edges, then record separate behavior and audiovisual results. | [Control coverage](FRONTEND-CONTROL-COVERAGE.md), `mcr_frontend_control_inventory.py --check`; state graph. | unexplored |
| FE-17 | Garage; economy and composition | Slots, items, texts, level ladders, sales, swaps, money box and trade-in follow the captures. Item animation follows the original focused-control counters (a fitted frozen frame matches in full). The original writes and clears the description line on hover; native only on click. Ram-Booster and Jumpjet ladders are unimplemented; Active armor charge, flat ladders of unlisted weapons and mines, two-slot swap and the trade-in formula are inferred. Championship loadouts are not persisted. | Implement the hover line; capture the untested purchases, locate the trade-in routine, add championship saving. | [Garage routes](../analysis/evidence/FRONTEND-GARAGE-ROUTES.md), [animation evidence](../analysis/evidence/FRONTEND-ANIMATION.md), `frontend_garage` tests, `frontend-parity-garage*`. | divergent |
| FE-16 | Left-hand panels; slide-in animation | The eleven steps of `0x447390` now travel the original width (one pixel less than before) and carry no focus, check marks, volume position or Options headings; Options frames at steps 0, 1, 5, 6, 7 and 10 differ in 5..40 pixels. Step rate follows the display flip and is not established (native 16 ms); other panels' travelling contents and the off-screen row wrap are unverified. | Measure on vsynced hardware; capture other panels mid-slide. | [Animation evidence](../analysis/evidence/FRONTEND-ANIMATION.md), `mcr_frontend_sequence.py --slide-dir`. | unverified |

## Coverage

| Dimension | Covered | Denominator | Notes |
| --- | --- | --- | --- |
| Dialog templates composed and matched | 20 | 33 | 3 partial or unreachable, 10 not built |
| Reference checkpoints compared | 79 | 83 | the other 4 are race, result and rating screens no native route reaches |
| Behaviour edges | not totalled | not established | the [state graph](FRONTEND-STATE-GRAPH.md) is not an exhaustive edge inventory (FE-15) |
| Template controls exercised in the original | 133 | 212 | [control coverage](FRONTEND-CONTROL-COVERAGE.md); activated at least once, not every context |
| Template controls implemented natively | 109 | 212 | 18 partial, 85 absent; no parity claim |
| Multiplayer, Versus and Fun controls exercised in the original | 32 | 45 | [routes note](../analysis/evidence/FRONTEND-MULTIPLAYER-ROUTES.md); one environment, not all frontend controls |
| Animations compared as sequences | 6 | 6 | intro frame content, course preview and car rotation (sampled frames); garage items and pointer (timed bursts); Options panel slide-in (frames only, rate not established) |
| Audible output compared | 4 | not totalled | DAT 358 intro and effects 192/193/194, recorded at volumes 100 and 50; other frontend, race and video sounds not compared |

The untracked original captures and generated native captures stay under
`analysis/raw/`. Inferred assignments and screenshot timing do not establish
animation parity. All paths remain open until their stated verification is
performed.
