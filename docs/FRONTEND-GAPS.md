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
| FE-03 | Single Player and Multiplayer; routes | Several visible controls and return paths are not captured or are unresolved in native. | Explore every outgoing edge and implement observed transitions; retain a reversible unsupported gameplay boundary. | State graph `Unknown` edges; original and native scenario for each edge. | unexplored |
| FE-04 | Vehicle selector; selection and preview | The preview was drawn from underneath (the software depth sense was inverted for the picker); fixed. Micro and Streetcruiser now match the captured geometry and livery at a fitted angle. Lighting is flatter, placement differs by a few pixels, and rotation phase/timing, other six models and colour choice are unverified. | Recover picker lighting, screen origin and rotation timing; capture all eight models. | English selector captures; angle-sweep comparison (local); [picker evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md). | divergent |
| FE-05 | Course selector; selection and preview | The first course preview matches all 32,768 RGB565 pixels at fitted phase 52; all 35 assets are loaded, while other course captures and animation cadence remain unverified. Random is fixed to one slot. | Verify every course and animation phase, recover timing and random choice. | English Time Trial selector and saved course evidence; compare all stages and boundaries. | divergent |
| FE-06 | Time Trial; completion and return | Finish box, record update, restart and return to the course selector are implemented and replayed; the box matches except 78 pixels. | Verify repeated sessions and the finish-box engine sound by ear. | [Finish evidence](../analysis/evidence/FRONTEND-TIME-TRIAL-FINISH.md), `frontend-time-trial-finish`. | verified |
| FE-07 | Intro; visual, timing and audio | Native decodes all frames and PCM, but original output pixels, timing, gain and fresh-profile destination are not matched. | Trace original decoder/display masks and audio timing; compare synchronized sequences and skip paths. | [Intro evidence](../analysis/evidence/FRONTEND-INTRO-DECODER.md). | divergent |
| FE-08 | Main; buttons and frame | Composed from template 0xC9; the captured frame differs only in the pointer. Hover/pressed states beyond captures remain open. | Trace and compare all states and reproduce or align pointer presentation. | `20261126T191049Z-358870` versus `20261127T143245.266001Z`; comparator in `analysis/scripts/compare_frontend_frames.py`. | unverified |
| FE-09 | Drivers and picker; list and frame | Drivers and picker lists are composed from templates 0x69/0xD4; captured frames differ only in the pointer. Other list states remain open. | Recover list widget and frame drawing; compare selected and empty rows with matching cursor state. | Picker original `20261126T191248Z-364924/picker-55s.ppm.png` and native `20261127T142552.393461Z/frontend-3.bmp`. | divergent |
| FE-10 | All dialogs and setup screens; composition | Screens with an original reference are composed from templates and DAT art; remaining differences are pointer, animation phase and unmodelled state (car texture choice, garage upgrades, results tables, network templates). The pointer itself is not recovered. See the dialog specification. | Recover resources, layout and blend paths for each mapped state; capture all control states. | State graph and English captures; per-screen region comparisons required. | divergent |
| FE-11 | Menu audio and effects | The original has no menu music. IDs 192/193/194 follow the observed per-interaction rules; garage 194/195, championship screens and audible mix remain unverified. | Trace remaining screens and compare recorded output. | [Audio note](../analysis/evidence/FRONTEND-AUDIO.md), `frontend-menu-sounds`. | unverified |
| FE-12 | Frontend differential QA | Native smoke is a fixed click sequence, original captures use scheduled input, and comparator currently reports one region only. | Add named shared scenarios, checkpoint validation, cached native replay, images, regional and sequence reports. | `mcr-native-frontend-smoke.py`, `run-mcr03-wine.sh`, `compare_frontend_frames.py`. | missing |
| FE-13 | Pause, race and return; presentation/audio | Existing smoke exercises pause/cancel and re-entry, without proving pause display, sound, timer, input and resource reset against original. | Compare original pause and resumed/cancelled sessions; verify stale input, audio, HUD and simulation reset. | Existing native smoke and English pause captures. | unverified |
| FE-14 | Other-mode backend boundary | Native stops Championship Start at an explicit notice; frontend paths and preservation of setup state are incomplete. | Complete original frontend routes and keep mode gameplay unsupported without fabricating results. | Championship route graph and selector captures. | divergent |
| FE-15 | Frontend coverage | Mapped screens and controls are not an exhaustive independent denominator; fresh and populated profiles differ. | Exhaustively enumerate reachable states and edges, then record separate behavior and audiovisual results. | State graph and original capture queue. | unexplored |
| FE-16 | Left-hand panels; slide-in animation | Native reproduces the eleven-step darkening strip and incoming controls of `0x447390`. Frame pacing is inferred (60 Hz), the original off-screen row wrap is omitted, and no frame sequence has been compared. | Capture the original sequence and compare frames and timing. | [Audio note](../analysis/evidence/FRONTEND-AUDIO.md); static loop and unit test only. | unverified |

The untracked original captures and generated native captures stay under
`analysis/raw/`. Inferred assignments and screenshot timing do not establish
animation parity. All paths remain open until their stated verification is
performed.
