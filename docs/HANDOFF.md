---
title: "Project Handoff"
summary: "Compact current-state handoff: last integrated milestone, verified capabilities, open questions, next milestone, reproduction commands and environment limits. Read this first when resuming work; it replaces, not extends, the research log."
category: handoff
status: current
tags:
  - handoff
  - current-state
  - agents
---

# Project handoff

Last updated after: **MCR-07**, currently under review in
[Draft PR #10](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/10).

## Maintenance contract

- Update this file when a material milestone lands or the current
  investigation focus changes. Do not append a chapter per working session.
- Replace outdated *current state* text in place. Move dated detail to the
  evidence note that owns it, and to the [research log](RESEARCH-LOG.md) only
  if the chronology matters.
- Keep it short enough to read in one pass. Details stay behind links.

## Canonical reference

Asphalt Duell only, hash-pinned:

- `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- `datfile.dat` SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`

eGames Mini Car Racing is out of scope ([ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md)).

## Current state

- Native SDL3/OpenGL vehicle viewer for all 104 known vehicle resources
  (8 model rows × 13 variants), with indexed textures, supported wheel
  assembly and an optional integer scanline preview.
- Native SDL3/OpenGL course viewer for the 50 static selector-table candidate
  IDs (0–39 and 41–50). It opens on the partial course tile raster; `V` switches
  to the retained free-camera view of decoded 64×64 elevation grids and source
  triangle records in diagnostic colors. A headless batch captured all 50 at
  one shared default camera; some show unfilled black map regions. Camera-
  aligned RGB565 background comparisons now cover resources 0, 1, and 2:
  resource 0 matches 293,081/294,400 pixels; Liga A stage 2/resource 1 at
  (5751,2261) matches 293,397/294,400; and stage 3/resource 2 at
  `(5914,1463)` matches 294,350/294,400. Their 1,319, 1,003, and 50
  differences remain unexplained. Liga A through Liga G stages
  1–5 map in order to candidates 0–4, 5–9, 10–14, 15–19, 20–24, 25–29,
  and 30–34. Thirty-five qualitative panels cover exactly five stages for
  each of A–G; they are not camera-aligned. Repeated Liga A selector preview
  frames show one animated circuit and are not extra stages.
  Static row 7 contains candidates 35–39, but its visible category and
  runtime availability are unknown. The pinned EXE now provides a static
  Moon-text lead and row-7 control-flow evidence; neither connects Moon to
  those candidates. The complete category mapping remains open. The owner
  confirmed five stages per Liga. A direct lookup trace in
  run `20261106T035826Z-2790066` sampled row 6, slot 0 returning candidate 30
  when Liga G stage 1 was first reached. Five more `>>` presses left the label
  at G, and confirmation read candidate 30 in full. That route did not expose
  row 7. Other selector paths and live values for other stages remain open.
  The owner describes Moon as special Liga H, reachable only after deep
  campaign progress; that route and any connection to static row 7 remain
  unverified. See the static lead in the
  [MCR-07 track inventory](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).
- The original course background path is traced through `FUN_0044bd80` and
  its tile helpers. One isolated run captured the complete 640×460 RGB565
  background and a tile's decoder/color/lookup buffers. Portable code now
  builds the default palette swizzle from the owner constructor and resolves
  RGB565 masks to the channel shifts and widths. It uses those results with
  the captured course parameter to generate both lookup tables and matches
  all table bytes, the first 256 decoded words, working colors, and the tile's
  256 RGB565 pixels. One top-left clipped tile also matches all 99 visible
  pixels. The portable 512-row map compositor reproduces 293,081 of 294,400
  pixels for one captured course-0 camera state. It has 1,319 mismatches over
  67 tile cells; the concentration in nonzero-prefix patterns is observed but
  its cause is unknown. The compositor is displayed in the native viewer.
- Portable C++ libraries for the DAT index, record chain, resource 139,
  vehicle and course payloads, plus graphics-free render data.
- Isolated headless Wine/Xvfb runner for original-game observation.
- Not a playable game. Vehicle physics, collision response, race logic, audio,
  and the complete race-scene object/material pipeline remain unimplemented.

## Verified capabilities

Fidelity levels and wording follow [COMPARISON.md](COMPARISON.md); per-function
status is in [FUNCTION_MAP.md](FUNCTION_MAP.md); intentional differences are in
[DEVIATIONS.md](DEVIATIONS.md).

- 104/104 resources pass the native pipeline stages in the schema-9 report.
- Sampled live original vehicle geometry and mode-1 pixels match within the
  stated tolerances; see the MCR-06 baseline in [COMPARISON.md](COMPARISON.md#current-baseline-mcr-06-fidelity-boundary).
- The pinned executable renders the course tile background before generic
  scene submission. In run `20261105T113016Z-2313413`, the pre-generic target's
  first 460 rows match the earlier course-0 target byte-for-byte; the native
  raster matches 293,081/294,400 RGB565 words (99.5526%). In no-input G1 run
  `20261106T071148Z-2843693`, raw resource `0x1e` had zero coordinate deltas,
  so both tile gates returned AL=0 before DirectDraw Lock. In G1 movement run
  `20261106T081422Z-2860383`, the validated 10-second Up input was followed by
  deltas `+0x3b8=639`, `+0x3c8=-153`; both gates returned AL=1 and both Locks
  succeeded. `FUN_0044bd80` received two full-width clip regions covering the
  visible 640×460 map target at camera `(8300,1403)`. The moving target differs
  from the no-input target in 281,934 visible RGB565 words, with no aligned
  native comparison. The 115-second race capture is clean; a later 140-second
  screen shows a Wine Program Error dialog, and the bounded run ended at status
  124 after GDB detached. A separate Up run `20261106T075234Z-2854122` captured
  four type-2 records in scene list `+0x1ac08`. Static x86 analysis now shows
  that `FUN_00420e80` fills this array from active slots in an 80-entry runtime
  owner table; the table is initialized with race entities and updated from
  per-entity processing. In `20261106T123741Z-2892438`, four such records were
  present for raw course resource `0x02`; the first sampled polygon had no net
  target-word change. Follow-up run `20261106T153326Z-2975014` tied the
  `+0x1ac08` head node to slot 3 of that table, the type-2 object-render return,
  and a 16-bit store that changed main-target pixel `(305,225)` from `0x93ec`
  to `0xc52b`. The entry's visual type and asset/material dependency remain
  unknown; this trace does not identify static course scenery, and the
  corrected GDB value logger has not passed a follow-up runtime trace.
  In Liga A stage 3/resource 2 run `20261106T164821Z-3005578`, the
  pre-generic target showed desert ground, road, bridge, gantry, and cacti.
  The generic queues held one vehicle-compatible type-0 mesh and no other
  type-1–4 nodes. Both tile gates returned `AL=0`, so the target may retain
  earlier-frame pixels. A follow-up run `20261106T171906Z-3011821` activated
  both redraw gates and captured camera `(5914,1463)`; the portable resource-2
  background matches 294,350/294,400 visible RGB565 pixels there (99.9830%),
  leaving 50 unclassified differences. This background comparison excludes
  the car, HUD, and dynamic objects. The course face table's collision/query paths are static and still do not
  establish any course-face draw path. See the
  [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
- Static selector tables contain 50 candidate IDs (0–39 and 41–50), and all
  50 pass the portable map, height/triangle parser and geometry-preparation audit.
  The native viewer also renders a partial tile-map capture for each at its
  shared default camera; the ignored manifest and contact sheet are under
  `analysis/raw/mcr07/candidate-raster-captures/`. This broadens renderer
  coverage, not the verified original-track inventory.
  Per owner confirmation, each Liga has five stages. Clean UI captures and
  race evidence map Liga A stages 1–5 to DAT resources 0–4, matching the five
  distinct IDs in ordinary static table row 0. Five Liga B selector states
  and separate post-confirmation race/read runs correlate stages 1–5 in order
  with complete DAT resources 5–9. Five Liga C selector states and separate
  post-confirmation race/read runs now correlate stages 1–5 with complete DAT
  resources 10–14. Five Liga D preview/race/read runs correlate stages 1–5
  with complete resources 15–19. Five Liga E preview/race/read runs correlate
  stages 1–5 with resources 20–24, Liga F with 25–29, and Liga G with 30–34.
  One direct lookup sample observed row 6, slot 0 returning candidate 30 for
  G stage 1; other live row/slot values remain unsampled. All F/G runs passed
  isolation smoke and hash checks and read each complete resource with zero
  failed reads. Their deadline statuses remain unresolved; F3 and F4 logged X11
  `BadWindow` at shutdown, and the first F5 attempt was excluded because it
  stayed on the main menu. Thirty-five qualitative original/native panels are
  attached to Draft PR #10; four supplemental images now show the Liga A
  stage-3 race viewport and camera-aligned background comparison. The PR
  remains open and Draft. Liga A stages 1,
  4, and 5 share road/terrain content, while the default partial rasters for
  stages 2 and 3 miss road portions. Liga B stage 1's default raster misses
  volcanic terrain and the race gantry; stages 2–5 show shared road or terrain
  features in qualitative, non-aligned comparisons. Liga C stages 1–5 have
  qualitative pairs for road, terrain, curbs, and the snow scene. Liga D
  stages 1 and 3 share snow, stage 2's default raster is mostly unfilled, and
  stages 4–5 share green terrain, fencing, or road details. Liga E stages 1–5
  share road and terrain features including bridge/railings, snow/ice, foliage,
  curbs, and volcanic terrain. Liga F stage 1 misses most of the original road
  and stage 5 has a mostly unfilled native raster; its other stages share
  visible road or terrain features. Liga G stages 1–5 share road, snow, curb,
  volcanic, or desert features. Camera alignment
  and full-scene content remain open. Static analysis finds
  five distinct triples in each of eight ordinary rows, repeated identically
  in slots 5–9; one handler still indexes ten positions before advancing rows,
  so the duplicate half's purpose is unresolved. Row 7 contains candidates
  35–39, but its visible label and runtime availability are unknown. A
  separate text range includes Liga I/J and Moon/Mond strings without a
  proven link to row 7. Another bounded route shows Liga A–G; three more `>>`
  presses at G left the label unchanged. A stable-window run with five more
  `>>` presses at G also showed G; after confirmation it loaded candidate 30
  (stage 1), not a row-7 candidate. Two bounded `Zufall` samples showed F;
  confirming the repeated sample loaded candidate 28 (Liga F stage 4). An
  extra `>>` at G loaded candidate 30 (stage 1). A fast ten-click `>` probe
  ended at G stage 5 (candidate 34), but does not establish which clicks
  registered. Two earlier 2026-11-06 attempts that stayed at the main menu
  remain excluded from selector evidence. Other routes and the live row/slot
  fields are still unresolved. See the
  [MCR-07 candidate matrix](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).

## Open questions

Remaining MCR-06 items are listed in [MCR-06-HANDOFF.md](MCR-06-HANDOFF.md).
MCR-07 follow-up questions:

1. Isolate the remaining 1,319 course-0 raster differences, 1,003
   resource-1 differences, and 50 resource-2 differences, then verify more
   clipped-edge and camera states across Liga A–G.
   The parsed course parameter now feeds the
   pattern lookup; the viewer currently uses the captured RGB565 masks rather
   than acquiring a host format. A local x86 disassembly confirms the
   implemented prefix-word remapping rule, but the nonzero-prefix runtime
   buffer capture in run `20261106T000916Z-2621579` failed inside GDB before
   the course-map call. Four bounded retries also failed before capturing a
   nonzero-prefix tile; one repeated the step-over assertion before the map
   entry. The evidence note records their limits and marks the timing as an
   inference. The next attempt needs a different stop mechanism timed to the
   picker’s course-map draw.
2. The owner confirms five stages per Liga; repeated selector preview and
   no-input animation frames show one circuit and are not additional stages.
   Runtime evidence currently covers Liga A–G. Continue the complete
   category/mode inventory by tracing the row-7 path and the bilingual Moon
   text, then obtain deep-campaign runtime evidence if available. Do not infer
   a Moon-to-row-7 mapping from static evidence alone.
3. The course-face table is connected to collision, ground-contact, and entity
   transform queries, but no course-face-to-draw path is established. A G1
   movement sample confirms that nonzero coordinate deltas reach both
   `FUN_0044bd80` calls and that DirectDraw Lock succeeds. The resource-2
   background now matches 294,350/294,400 visible pixels at the observed
   camera, with 50 differences still open. Liga A stage 2/resource 1 now has
   a full-screen camera-aligned comparison at (5751,2261) with 1,003
   differences. Runs `20261106T123741Z-2892438` and
   `20261106T153326Z-2975014` reached `FUN_0043a090` on the main scene target.
   The latter's type-2 node is now matched to slot 3 of an 80-entry runtime
   table initialized and updated with race entities. Its exact visual subject
   and asset/material dependency remain unresolved, and this dynamic path does
   not identify static course scenery. The new Liga A stage 3/resource 2
   sample found the road, bridge, gantry, and cacti in the pre-generic target,
   while both tile gates returned `AL=0` and the generic queues held only the
   vehicle-compatible mesh. Establish when that background target is first
   populated; then classify the 50 differences, inspect remaining scene
   inputs, and capture a live face
   candidate/contact before making any course-face rendering claim.
4. Resolve MCR-06 row-mask semantics, live wheel-angle sampling, picker
   vertex-buffer lifecycle, and other original display formats as separately
   scoped work.

## Next technical milestone

MCR-07 has identified the visible course background renderer and connected
the portable map traversal to the native viewer. At the first generic scene
call in active-race run `20261105T113016Z-2313413`, the pre-generic target's
first 460 rows match the earlier original course-0 target byte-for-byte; the
native raster matches 293,081/294,400 RGB565 words (99.5526%). A separate
camera-aligned Liga A stage-3/resource-2 background comparison matches
294,350/294,400 visible pixels at `(5914,1463)`, with 50 differences not yet
classified. The new Liga A stage-2/resource-1 full-screen target at
`(5751,2261)` matches 293,397/294,400 pixels, with 1,003 differences not yet
classified. These background comparisons exclude the car, HUD, and dynamic
scene objects. Thirty-five qualitative panels cover exactly five stages in
each Liga A–G. Liga A stages 1, 4, and 5 share
road and terrain; stages 2 and 3 remain incomplete at the default map camera.
Liga B stage 1 misses volcanic terrain and the race gantry; stages 2–5 show
shared road or terrain features. Liga C stages 1–5 show qualitative shared
road, terrain, curb, and snow-scene features. Liga D stages 1 and 3 share
snow; stage 2's native raster is mostly unfilled; stages 4–5 share green
terrain, fencing, or road details. Liga E stages 1–5 share road and terrain
features including bridge/railings, snow/ice, foliage, curbs, and volcanic
terrain. Liga F stage 1 misses most of the original road and stage 5 has a
mostly unfilled native raster; F stages 2–4 share road or terrain details.
Liga G stages 1–5 share road, snow, curb, volcanic, or desert features. These
comparisons are not camera-aligned.
The 1,319 course-0, 1,003 resource-1, and 50 resource-2 differences remain
unresolved. Static analysis connects the
28-byte course-face table to collision and ground-contact queries, but no draw
consumer is established. The tile path now has both observations: a no-input
G1 frame with zero deltas and skipped tile calls, and a validated Up frame
with nonzero deltas, AL=1 gates, successful Locks, and two redraw rectangles.
The moved target has no aligned native comparison. A later active-race trace
for raw course resource `0x02` tied the `+0x1ac08` type-2 head to slot 3 of an
80-entry runtime owner table initialized and updated with race entities; its
draw call changed one RGB565 word at `(305,225)`. The exact visual type and
asset/material dependency remain unknown, and the target was not captured as a
full before/after image. This does not identify static scenery. The first
frame that populated the background target also remains open. In Liga A stage
3/resource 2 run `20261106T164821Z-3005578`, the pre-generic target showed a
diagonal road, bridge, gantry, and cacti even though both tile gates returned
`AL=0`; that target may retain earlier-frame pixels. A later bounded run
passed both tile gates and captured the camera and edge clips; the portable
comparison now has 294,350/294,400 exact visible pixels. Next classify the
remaining pixel differences and extend camera-aligned comparisons across the
remaining A–G stages. The existing A–G comparison set has five stages per
Liga. Repeated selector frames show one animated circuit, not extra stages.
In parallel, complete the selector/campaign inventory beyond G. The static
Moon text ID, row-7 path, and desaturated row-7 candidate previews support a
Moon hypothesis only; runtime evidence must establish the displayed category
and resource. One isolated pre-race entry for resource 0
had zero point samples; a live face candidate/contact remains open.
Continue to defer gameplay and physics
until their own evidence and scope are ready.

## Reproduce

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py        # documentation validation
```

Viewer build and controls: [MCR-07 track viewer guide](MCR-07-TRACK-WORLD-VIEWER.md).

Test categories and per-category commands: [CONTRIBUTING.md](../CONTRIBUTING.md#test-categories).
Asset-dependent tests skip with code 77 when the canonical files are absent.

## Environment limitations

- Original-runtime experiments use the isolated headless runner only; see
  [AGENTS.md](../AGENTS.md) and the [workflow](WORKFLOW.md).
- Remote CI skips Draft PRs; local runs are the verification.
- The protected canonical-asset workflow (`.github/workflows/mcr06-protected-assets.yml`)
  is on `main` since PR #8, but no remote protected run exists. Checked with
  read-only `gh` on 2026-11-03: no repository environments (so
  `original-asset-validation` is not configured), zero repository self-hosted
  runners (none with `mcr-private-assets`), and no branch protection or rulesets
  on `main`. These checks cover repository-level settings only.
- Canonical assets and captures are local and ignored by Git.

## Where history lives

[MCR-06 handoff](MCR-06-HANDOFF.md) (milestone record), [research log](RESEARCH-LOG.md)
(chronology), [evidence](../analysis/evidence/README.md) (provenance).
