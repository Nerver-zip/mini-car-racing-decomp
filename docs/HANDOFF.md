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
  one shared camera; some show unfilled black map regions. Only candidate 0
  has a pixel-level original raster comparison. Liga A through Liga G stages
  1–5 map in order to candidates 0–4, 5–9, 10–14, 15–19, 20–24, 25–29,
  and 30–34. Thirty-five qualitative
  panels cover these sequences; they are not
  camera-aligned.
  Static row 7 contains candidates 35–39, but its visible category and
  runtime availability are unknown; category mappings beyond Liga G remain
  open. The owner confirmed five stages per Liga. A direct lookup trace in
  run `20261106T035826Z-2790066` sampled row 6, slot 0 returning candidate 30
  when Liga G stage 1 was first reached. Five more `>>` presses left the label
  at G, and confirmation read candidate 30 in full. That route did not expose
  row 7. Other selector paths and live values for other stages remain open.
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
- The pinned executable loads resources 0, 1, and 2 in three isolated race
  samples. `FUN_004215c0` calls the course tile raster before generic scene
  submission. In active-race run `20261105T113016Z-2313413`, the first 460 rows
  of the pre-generic scene target match the earlier original course-0 target
  byte-for-byte; the native raster matches 293,081/294,400 RGB565 words
  (99.5526%). This confirms the viewer's recognizable road/terrain/trackside
  background for one race state. At that generic pass, one queued mesh matches
  the selected vehicle (DAT 261, row 2, variant 8); the other two sampled list
  heads were empty. A later isolated run reached Liga G stage 1 after a
  2-second Up input and captured the type-0 vehicle-like node at
  `(8011, 1584, 22798)`, angles `(57681, 0, 0)`. This differs from the
  stationary run's `(6783, 2022, 3963)`, angles `(0, 0, 0)`, a cross-run
  observation consistent with vehicle motion. The other two list heads were
  empty again; no additional object source or same-frame native pose match was
  established. Five later no-input traces repeat the stationary pose. In
  run `20261106T071148Z-2843693`, the active G1 route selected raw resource
  `0x1e`; both tile-render gates returned zero because their indexed helper
  coordinate deltas were zero and the x86 paths returned before the lock
  wrapper. `FUN_00441740` computes those fields from current minus saved
  per-index coordinates, so the no-input sample skipped redraw at an unchanged
  position. The captured pre-generic target already contains the road, bridge,
  volcanic terrain, barriers, and gantry; the frame that first populated it
  remains unobserved. The
  28-byte course face table has a static spatial path
  through `FUN_0044c640`, `FUN_00421d70`, and per-frame candidate collection in
  `FUN_0044c4c0`, but no draw path from those faces is established. The course
  object's 268-vertex and 270-face tables remain distinct from the vehicle;
  its relationship to visible rendering is unresolved. See the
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
  stayed on the main menu. Thirty-five original/native panels are
  attached to Draft PR #10. Liga A stages 1,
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

1. Isolate the remaining 1,319 course-0 raster differences and verify more
   clipped-edge and camera states. The parsed course parameter now feeds the
   pattern lookup; the viewer currently uses the captured RGB565 masks rather
   than acquiring a host format. A local x86 disassembly confirms the
   implemented prefix-word remapping rule, but the nonzero-prefix runtime
   buffer capture in run `20261106T000916Z-2621579` failed inside GDB before
   the course-map call. Four bounded retries also failed before capturing a
   nonzero-prefix tile; one repeated the step-over assertion before the map
   entry. The evidence note records their limits and marks the timing as an
   inference. The next attempt needs a different stop mechanism timed to the
   picker’s course-map draw.
2. Extend the observed five-stage sequences across selectable categories
   beyond Liga G. Static row 7 contains candidates 35–39, but its visible
   label and runtime availability remain unknown; the text strings Liga I/J
   and Moon/Mond are not linked to it. A stable-window run reached Liga G;
   a direct lookup sample observed row 6, slot 0 returning candidate 30 for
   stage 1. Five additional `>>` presses left the label at G, and confirmation
   read candidate 30 in full. This tests one selector route and does not rule
   out other entry paths. Sample other stage slots, correlate any newly
   reached category with resource reads, and collect race captures.
   The owner confirmed five stages per Liga; the total category count remains
   open. The two earlier 2026-11-06 attempts at the main menu remain excluded.
3. The static course-face table is now connected to vehicle collision and
   ground-contact queries (`FUN_004117c0`, `FUN_00412190`, and
   `FUN_00412ad0`), plus an entity transform update (`FUN_0040ab00`). The
   scene-list preparation path (`FUN_00423a20`/`FUN_00424610`) and model
   software raster path (`FUN_004137a0`/`FUN_004142e0`) are also traced, but
   no course-face-to-draw path is established. Seven active-race samples have
   only the 198-vertex/318-face vehicle-like mesh in the depth-sorted list;
   the other two lists are empty in all seven. Six no-input samples share the
   stationary pose. One sample followed a 2-second Up input and records a
   different node position. In run `20261106T071148Z-2843693`, both tile-call
   gates returned zero for raw resource 30 because their indexed coordinate
   deltas were zero; `FUN_00441740` computes them from current minus saved
   coordinates, so this no-input frame skipped redraw at an unchanged
   position. The pre-generic target already contains the volcanic scene, but
   its first population was not captured. Capture a non-empty live face
   candidate/contact, trace additional objects to their resources, and connect
   the vehicle pose to the native course background.
4. Resolve MCR-06 row-mask semantics, live wheel-angle sampling, picker
   vertex-buffer lifecycle, and other original display formats as separately
   scoped work.

## Next technical milestone

MCR-07 has identified the visible course background renderer and connected
the portable map traversal to the native viewer. At the first generic scene
call in active-race run `20261105T113016Z-2313413`, the pre-generic target's
first 460 rows match the earlier original course-0 target byte-for-byte; the
native raster matches 293,081/294,400 RGB565 words (99.5526%). A background-only
original/native pair demonstrates the recognizable road, terrain, trees,
gantry, and trackside signs for one course-0 state. Thirty-five qualitative
panels cover Liga A through Liga G stages 1–5. Liga A stages 1, 4, and 5 share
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
The 1,319 differing pixels remain unresolved.
Static analysis now traces the 28-byte course-face table into vehicle
collision and ground-contact queries, with the height grid used when no face
candidate qualifies. The table is separate from the observed tile-map draw
path; no renderer consumer is established, and an exclusive physics-only role
is not proven. The frame builds five typed object arrays into three scene
lists; type-0 models reach a software textured-polygon raster path. Seven
active-race samples contain one 198-vertex/318-face vehicle-like mesh in the
depth-sorted list and null heads in the other two lists. Six no-input samples
share the same pose; one sample after a 2-second Up input has a different
position. This is cross-run runtime evidence, not a native-viewer match. In
G1 resource-30 run `20261106T071148Z-2843693`, both tile-render gates returned
zero because their indexed coordinate deltas were zero. `FUN_00441740` sets
these to current minus saved coordinates, so the no-input frame skipped a
tile redraw at an unchanged position. The target captured immediately before
the generic pass already contained the course background; the later screen
capture shows the vehicle and HUD over that scene. The initial saved-coordinate
state and the frame that first populated the target remain open.
One isolated pre-race entry for resource 0 had zero point samples. The next
work is to connect car placement, trace more scene objects and resources,
establish selectable categories beyond Liga G, and produce a full-scene view
with camera-aligned comparisons across more camera states.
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
