---
title: "Evidence Directory Guide"
summary: "Explains how evidence notes are written from TEMPLATE.md and indexes MCR-01 to MCR-07 and current frontend evidence. Global navigation lives in docs/INDEX.md."
category: directory-guide
status: current
tags:
  - evidence
  - provenance
---

# Evidence records

Create one Markdown note per investigated algorithm/format/subsystem, copying
[TEMPLATE.md](TEMPLATE.md). Only commit provenance, your own analysis and
non-copyrighted test vectors; keep large snapshots and proprietary binary
excerpts local.

This list covers only this directory. The global map of all documents, with
ownership and status, is [docs/INDEX.md](../../docs/INDEX.md).

## Evidence records (MCR-01 through MCR-07)

- [Startup, platform architecture/imports, and REA/Ghidra capability](STARTUP-AND-PLATFORM.md)
- [Asphalt Duell disc and executable inventory](ASPHALT-DUELL-ARTIFACTS.md)
- [Catalog methodology and results](DATFILE-CATALOG.md) and
  [metadata-only catalog](datfile-catalog.json)
- [Resource-139 structure and REA/Ghidra evidence](RESOURCE-139.md)
- [Prioritized archive consumers](RESOURCE-CONSUMERS.md)
- [MCR-02 structured-resource map, candidate ranking, and REA/Ghidra evidence](MCR-02-STRUCTURED-RESOURCE-MAP.md)
- [MCR-03 record lineage](MCR-03-RECORD-LINEAGE.md) and
  [isolated Wine runtime/screens](MCR-03-HEADLESS-WINE.md)
- [MCR-04 vehicle model resource mapping, payload layout, and parser evidence](MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md) and
  [portable resource-map specification](../../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md)
- [MCR-05 native vehicle renderer evidence](MCR-05-NATIVE-VEHICLE-RENDERER.md)
- [MCR-06 vehicle appearance evidence](MCR-06-VEHICLE-APPEARANCE.md) (large
  dated record; search by `FUN_` name or date), with its
  [104-resource stage matrix](MCR-06-STAGE-MATRIX.md) (generated block between markers, dated evidence maintained by hand) and the
  [visibility-resource audit](mcr06-visibility-resource-audit.json)
- [MCR-07 course-world evidence](MCR-07-COURSE-WORLD.md), including the
  visible tile-raster trace and decoder boundary, and the
  [selector candidate inventory](MCR-07-TRACK-INVENTORY.md)
- [Archive reader baseline](DATFILE-READER.md)

## Current frontend evidence

- [Frontend investigation](FRONTEND-INVESTIGATION.md): English reference
  observations, native frontend route smoke, profile effects, audio leads, and
  outstanding criteria.
- [Frontend Time Trial finish](FRONTEND-TIME-TRIAL-FINISH.md): post-finish
  run-out, race-again box, records and dialog composition.
- [Frontend network screens](FRONTEND-NETWORK.md): native DirectPlay sandbox
  option, session list, lobby and network panels.
- [Driver emblem and car paint](FRONTEND-EMBLEM.md): click cycle, record byte
  `0x7d`, selector and race paint.
- [Car graphics and shadow](FRONTEND-CAR-GRAPHICS.md): the two Options
  settings, their Time Trial overrides and the 2x2 comparison.
- [Time Trial ghost car](FRONTEND-GHOST.md): recording, session-only
  lifetime, playback and half-transparent drawing.
- [Frontend multiplayer routes](FRONTEND-MULTIPLAYER-ROUTES.md): multiplayer
  entry, split screen, Versus and Fun-mode options, and unreached network
  dialogs.
- [Frontend garage routes](FRONTEND-GARAGE-ROUTES.md): garage for all eight
  cars, item prices and upgrade rules, selector previews, game-menu routes and
  exit-box outcomes.
- [Frontend animation](FRONTEND-ANIMATION.md): garage item counters, pointer
  cycle, panel slide-in and sequence comparisons.
- [Frontend post-race screens](FRONTEND-POSTRACE.md): results, rating, not
  qualified, new league, Load Championship, garage hover text and four-player
  emblems.
- [Saved championship](FRONTEND-LOAD-CHAMPIONSHIP.md): save writer and
  reader, layout, Load Championship and the lost-save box.
- [Frontend audio](FRONTEND-AUDIO.md): background-music question, pause and
  finish box sounds, static call sites and private null-sink captures.
- [Frontend keyboard](FRONTEND-KEYBOARD.md): focus order, Enter and Escape,
  initial focus, combo lists, name field and key sounds.
- [Frontend preview timing](FRONTEND-PREVIEW-TIMING.md): vehicle rotation,
  course sweep and Random button, with implementation formulas.
- [Frontend intro decoder](FRONTEND-INTRO-DECODER.md): static original MSD0
  call/dataflow evidence, bounded native video/audio playback, full-entry
  decode validation, and unresolved original/native pixel parity.

Current project state and the MCR-06 milestone record are in
[HANDOFF.md](../../docs/HANDOFF.md) and
[MCR-06-HANDOFF.md](../../docs/MCR-06-HANDOFF.md).
