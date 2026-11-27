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
| FE-01 | Startup; fresh profile | Original may prompt for the first driver; native always starts with Player. | Recover profile initialization and persistence; reproduce both fresh and existing paths. | State graph startup; capture fresh English startup and repeat after restart. | missing |
| FE-02 | Drivers; profile and bindings | Original supports multiple drivers and persistent settings; native state is process-local and bindings are shared. | Recover on-disk fields and per-driver state; implement and verify restart. | [Profile format](../formats/ASPHALT-DUELL-PROFILE.md), driver captures. | missing |
| FE-03 | Single Player and Multiplayer; routes | Several visible controls and return paths are not captured or are unresolved in native. | Explore every outgoing edge and implement observed transitions; retain a reversible unsupported gameplay boundary. | State graph `Unknown` edges; original and native scenario for each edge. | unexplored |
| FE-04 | Vehicle selector; selection and preview | The original displays eight rotating cars; native now renders a rotating candidate variant with the existing picker renderer, but timing and pixel output are not matched. Micro and Streetcruiser advance to course selection; other purchase choices are unverified. | Verify all choices and purchase, recover preview transform, variant and animation; compare each model at matched phases. | English selector captures and [picker evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md). | divergent |
| FE-05 | Course selector; selection and preview | The first course preview matches all 32,768 RGB565 pixels at fitted phase 52; all 35 assets are loaded, while other course captures and animation cadence remain unverified. Random is fixed to one slot. | Verify every course and animation phase, recover timing and random choice. | English Time Trial selector and saved course evidence; compare all stages and boundaries. | divergent |
| FE-06 | Time Trial; completion and return | Esc/cancel/re-entry is exercised, but the original normal completion destination and native completion path are not established. | Capture original completion and implement the same destination; verify repeated session cleanup. | Existing one-lap capture ends before result; native smoke covers cancellation only. | unverified |
| FE-07 | Intro; visual, timing and audio | Native decodes all frames and PCM, but original output pixels, timing, gain and fresh-profile destination are not matched. | Trace original decoder/display masks and audio timing; compare synchronized sequences and skip paths. | [Intro evidence](../analysis/evidence/FRONTEND-INTRO-DECODER.md). | divergent |
| FE-08 | Main; buttons and frame | Six idle buttons match 3,450/3,450 RGB565 pixels each; full frame matches 307,021/307,200 pixels, with 179 differences in the original pointer area. Hover/pressed states remain open. | Trace and compare all states and reproduce or align pointer presentation. | `20261126T191049Z-358870` versus `20261127T143245.266001Z`; comparator in `analysis/scripts/compare_frontend_frames.py`. | unverified |
| FE-09 | Drivers and picker; list and frame | One Drivers panel state matches 76,753/76,875 RGB565 pixels, with the remaining 122 in the original pointer footprint; the picker likewise matches except 118 pointer pixels; alternate list states remain unverified. | Recover list widget and frame drawing; compare selected and empty rows with matching cursor state. | Picker original `20261126T191248Z-364924/picker-55s.ppm.png` and native `20261127T142552.393461Z/frontend-3.bmp`. | divergent |
| FE-10 | All dialogs and setup screens; composition | Native contains placeholder controls, approximate positions, missing artwork and incomplete widget states. The default-volume slider matches one 170x25 RGB565 reference region. | Recover resources, layout and blend paths for each mapped state; capture all control states. | State graph and English captures; per-screen region comparisons required. | divergent |
| FE-11 | Menu audio; music and effects | Intro PCM and two menu effects play natively; menu music and full trigger, timing and audible parity remain unverified. | Trace additional events and music and compare recorded output across transitions. | Frontend audio evidence and isolated PCM trace. | missing |
| FE-12 | Frontend differential QA | Native smoke is a fixed click sequence, original captures use scheduled input, and comparator currently reports one region only. | Add named shared scenarios, checkpoint validation, cached native replay, images, regional and sequence reports. | `mcr-native-frontend-smoke.py`, `run-mcr03-wine.sh`, `compare_frontend_frames.py`. | missing |
| FE-13 | Pause, race and return; presentation/audio | Existing smoke exercises pause/cancel and re-entry, without proving pause display, sound, timer, input and resource reset against original. | Compare original pause and resumed/cancelled sessions; verify stale input, audio, HUD and simulation reset. | Existing native smoke and English pause captures. | unverified |
| FE-14 | Other-mode backend boundary | Native stops Championship Start at an explicit notice; frontend paths and preservation of setup state are incomplete. | Complete original frontend routes and keep mode gameplay unsupported without fabricating results. | Championship route graph and selector captures. | divergent |
| FE-15 | Frontend coverage | Mapped screens and controls are not an exhaustive independent denominator; fresh and populated profiles differ. | Exhaustively enumerate reachable states and edges, then record separate behavior and audiovisual results. | State graph and original capture queue. | unexplored |

The untracked original captures and generated native captures stay under
`analysis/raw/`. Inferred assignments and screenshot timing do not establish
animation parity. All paths remain open until their stated verification is
performed.
