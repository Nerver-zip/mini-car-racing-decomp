---
title: "Roadmap"
summary: "Gated milestones from static baseline through native vertical slice, gameplay parity, mods and release, with exit gates, deferred items and risks."
category: plan
status: current
tags:
  - roadmap
  - milestones
---

# Roadmap — from unknown Windows binary to a moddable Linux game

These are **gated milestones**, not promises of automatic decompilation.
Advance only with artifacts that a second developer can reproduce. Estimates
below are ranges for one committed developer/agent workflow, not commitments.

**Canonical target:** Asphalt Duell, using the SHA-256-pinned reference build.
Compatibility with the eGames Mini Car Racing edition is not a milestone gate.
See [ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md).

**Current direction.** Single-human Versus and offline Championship are
playable. MCR-16 adds native Linux LAN play across Versus, Fun and
Championship, validated by the owner on 2026-12-16. MCR-18 packages
Windows and Linux builds that play each other over the LAN. See [release readiness](MCR-15-CHAMPIONSHIP-REPORT.md#release-readiness)
for the remaining work and the [handoff](HANDOFF.md) for commands.
The MCR-19 launcher now hosts [Classic and Enhanced](ENHANCED.md).
MCRE-01 introduces gamepads, analog driving and haptics. MCRE-02 adds
[high definition graphics](MCRE-02-REPORT.md). MCRE-03 adds the
[Championship Tour](MCRE-03-REPORT.md). MCRE-04 adds
[Driver Statistics](MCRE-04-REPORT.md). MCRE-05 turns the Tour into the
[World Tour](MCRE-05-REPORT.md), a campaign of its own. MCRE-06 is an
experiment on a branch with [21 new tracks](MCRE-06-REPORT.md), *Off the Road*, for the Time Trial. Future extensions
share the [feature registry](decisions/0005-ENHANCED.md) and preserve the
Classic simulation and save namespace.

## M0 — Preserve and identify (static baseline)

- [x] Identify the Asphalt Duell ISO, game executable, launcher and archive;
      keep all original/extracted bytes under ignored paths.
- [x] Inventory the local edition, PE type, hashes, file sizes, launcher path
      and disc-level DirectX/Manual payloads.
- [x] Demonstrate REA/Ghidra static analysis and trace startup into the
      archive, DirectDraw and DirectSound setup paths.
- [x] Confirm and document the 425-entry `datfile.dat` index; add a bounded
      C++ decoder and synthetic tests.

**Exit:** the Asphalt Duell static baseline, subsystem map, and bounded archive
index parser are ready for review. Bounded startup and one isolated race-start
capture are recorded under MCR-03; live renderer-state and gameplay-fidelity
gates remain open. Cross-edition comparison is not required.

## M1 — Content archaeology (several sessions to weeks)

- [x] Catalog all 425 archive entries and add a bounded structural decoder for
      resource 139; its semantic type remains unknown.
- [x] MCR-02: trace the prioritized ID 218–252 and Priority-B state-resource
      load paths through the deepest consumers established by static evidence;
      keep game roles unassigned where usage does not identify them.
- [x] MCR-03: trace the 108-byte in-memory record fields and mode-specific
      consumers; keep their DAT origin and gameplay role unresolved where the
      evidence does not identify them.
- [x] Document the `FUN_0043fd70` variable-step chain and add a bounded
      platform-independent view with synthetic and optional local-archive tests.
- [x] MCR-04: map IDs 253–356 to the executable's per-driver model/variant
      lookup, trace them through the native loader, and add a bounded portable
      C++ lookup linked to the payload parser.
- [ ] Identify track and menu resources through additional signatures,
      references, and consumer behavior.
- [ ] Identify remaining readers/decompressors and trace additional coordinate
      transforms using REA/Ghidra; MCR-02 covers only selected loader paths.
- [x] Write initial evidence-supported specs and bounded parsers for the
      archive index, resource 139, the variable-step record chain, and the
      MCR-04 mode payload layout found in IDs 253–356.
- [x] MCR-04: decode all 104 mode-1 resources in eight 13-entry per-driver
      model rows as bounded vertex/face/palette/texture payloads; retain
      opaque fields and keep individual model names and variant semantics
      unresolved.
- [ ] Recover and test additional payload formats, including count/hash
      comparisons against their local original resources.
- [ ] Decide whether original files can be loaded directly on Linux or require
      a **local-only** conversion step.

**Exit:** at least one track and one car, plus required textures/audio, can be
parsed and inspected without rendering. No proprietary bytes are included in Git.

The MCR-02 results are recorded in the
[structured-resource consumer map](../analysis/evidence/MCR-02-STRUCTURED-RESOURCE-MAP.md)
and [record-chain specification](../formats/ASPHALT-DUELL-RECORD-CHAIN.md).
The MCR-03 record lineage and consumer trace is recorded in
[MCR-03-RECORD-LINEAGE.md](../analysis/evidence/MCR-03-RECORD-LINEAGE.md).
The MCR-04 vehicle-model resource mapping, candidate payload layout, and tests
are recorded in
[MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md](../analysis/evidence/MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md),
[the mode-payload specification](../formats/ASPHALT-DUELL-MESH-PAYLOAD.md),
and [the model/variant map](../formats/ASPHALT-DUELL-VEHICLE-RESOURCE-MAP.md).
The variable-step record-chain structure is reproducible, but its semantic
role is unresolved. Initialization, selected-ID population, reset,
construction, and bulk-update writers for the MCR-03 108-byte records are
identified, but their DAT origin remains unresolved. MCR-04 ties IDs 253–356
to an 8-by-13 per-driver vehicle-model lookup and its structured-payload
loader. Individual vehicle names, exact runtime selection, and track-resource
identity remain unknown. The picker-text evidence narrows the naming gap. MCR-04
verifies the static text lookup for rows 0 and 1 (`Micro`, `Kleinwagen`). MCR-05
screen captures show `Meloreas` and `Hengst` at six and seven picker steps, and
their row 6 and row 7 association is inferred. The MCR-05 roadmap states that
the pinned text table derives all eight rows; the MCR-04 table itself enumerates
only text IDs `0xb0` and `0xb1`. M1 remains open until track data and required
textures/audio are identified and inspected.

## MCR-05 — Native vehicle rendering and catalog viewer (complete)

- [x] Start from updated `main` after MCR-04 PR #6 merged.
- [x] Select SDL3 plus OpenGL 3.3 Core and isolate graphics behind a renderer
      library; preserve a graphics-free core preset.
- [x] Load original DAT resources through the existing index/map/payload
      readers and preserve source integer coordinates and face fields.
- [x] Add reusable camera, interactive model/variant selection, solid and
      wireframe display, and a diagnostic texture/palette gallery.
- [x] Render all 104 mapped resources through GPU upload and draw under Mesa
      llvmpipe; the local depth-coverage report records visible geometry for
      every resource.
- [x] Add synthetic geometry/material/camera/selection tests, a real graphics
      context smoke test, and a local JSON batch-validation command.
- [x] Trace original texture-sample palette indexing, palette-ramp generation,
      face-channel width reduction, and generated face normals in the loader
      helpers. At MCR-05 completion their DirectDraw submission remained
      unresolved; the MCR-06 follow-up now traces the projected scanline and
      view-specific DirectDraw resolve paths.
- [x] Compare representative picker models against isolated captures. Original
      picker captures directly confirm rows 0/1, and six-/seven-step captures
      show `Meloreas`/`Hengst`. The pinned-build selector and text table derive
      all eight rows. A focused process-memory sample observes the live row at
      embedded preview child `+0x1820` and integer angle at `+0x1824`; its
      selected renderer and face-table pointer are recorded. A follow-up
      samples the selected material descriptors and compares their indexed
      bytes against the corresponding DAT variants.
- [x] MCR-06 follow-up traced helper outputs through the DirectDraw
      texture/face submission path and implemented UV sampling and
      channel-to-mask mapping for the observed RGB565 mode. Span-buffer alias
      and other display formats remain open in MCR-06.
- [x] Run clean Linux CI and review the MCR-05 limits. PR #7 merged on
      2026-11-01 after two successful `linux` checks.

The implementation and current evidence are documented in
[ADR-0002](decisions/0002-NATIVE-VEHICLE-RENDERER.md), the
[viewer guide](MCR-05-NATIVE-VEHICLE-VIEWER.md), and the
[MCR-05 evidence note](../analysis/evidence/MCR-05-NATIVE-VEHICLE-RENDERER.md).

MCR-05 PR #7 merged into `main` on 2026-11-01. Its diagnostic vehicle viewer
is the baseline for MCR-06. MCR-06 has traced selector binding, indexed texture
sampling, projected face geometry, and native face-normal/intensity arithmetic.
Picker lighting inputs, live wheel-angle values, exact quad rasterization,
and matched visual parity remain open.

## MCR-06 — Original vehicle appearance reconstruction (complete)

MCR-06 completes the evidence-supported native vehicle-appearance viewer for
all 8 model rows and 13 DAT variants. It does not claim a playable game or
full original-image parity. The current result and validation boundaries are
summarized in the [MCR-06 handoff](MCR-06-HANDOFF.md).

- [x] Preserve the pinned Asphalt Duell EXE/DAT identities and bounded parser
      behavior. The viewer builds on the portable C++20 render-data library
      and keeps SDL3/OpenGL in the native renderer.
- [x] Reconstruct and implement signed face-selector binding, packed UV
      addressing, indexed samples, palette conversion, and the observed
      RGB565 path. Keep the GPU texture view and the optional integer
      scanline/resolve preview available alongside diagnostic modes.
- [x] Add the mode-1 four-wheel geometry and the hash-checked executable-owned
      cap texture. Steering and spin are available as diagnostic poses; live
      wheel-angle values are not sampled by the viewer.
- [x] Observe all eight picker rows and match their sampled material buffers
      to variant 8. Started-race samples bind rows 0–7 to DAT geometry and
      compare covered mode-1 output to near-time screenshots. Those
      comparisons are not frame-locked and do not establish viewer parity.
- [x] Resolve tested course-resource selection for DAT 0/1/2 and match the
      runtime map grids and sampled helper output to those payloads. The
      viewer does not apply the native course row masks, and flag suppression
      semantics remain unverified.
- [x] Run the local development and graphics-free suites and the canonical
      104-resource validation. The local schema-9 report has 104/104 passes for
      its declared pipeline stages; all original-image rows remain
      `NOT_COMPARED`.
- [x] Merge MCR-06 to `main` through PR #8 as `a9e11c5` (2026-11-03). The PR
      was kept Draft during review, so its public `linux` check was skipped
      under the Draft policy; it was later marked ready and its `linux` runs
      reported `SUCCESS`. The protected workflow is now on `main`, but the
      repository has no `original-asset-validation` environment, self-hosted
      runner, or branch protection (checked 2026-11-03).

### Deferred beyond MCR-06

1. Frame-matched viewer comparisons for exact projection, lighting, quad
   coverage, and final pixels.
2. Native course row-mask application after the flag and suppression
   semantics are resolved.
3. Picker vertex-buffer lifecycle and complete live face/corner/UV matching.
4. Exact DirectDraw/root-pixel provenance and other original display formats.
5. Live wheel-angle sampling and nonzero-angle pixel comparison.
6. Protected remote canonical-asset CI setup, if the project needs it: the
   workflow is on `main`; the environment, dedicated runner and branch
   protection are not configured.

These items are recorded for later work; MCR-07 investigated course data
without changing the MCR-06 vehicle comparison boundary.
The detailed static/runtime evidence and dated research chronology remain in
[vehicle appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md),
[the stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md),
[the validation guide](MCR-06-APPEARANCE-VALIDATION.md), and
[the research log](RESEARCH-LOG.md).

## MCR-07 — Reconstruct the actual race environment

The original course background renderer is traced: `FUN_0044bd80` draws course
tile patterns to a 640×460 RGB565 target before the generic scene pass. The
native viewer opens on the camera-aligned course raster composed from DAT
tiles, using observed camera states for resources 0-2 and tile-coverage
navigation starts for resources 3-34. `V` switches to the inferred
textured-heightfield survey view, with the indexed DAT course-face surface
visible by default. `--free-camera` starts in that survey; `G` selects its lower
terrain-following preset. `M` toggles the face surface and
`--no-mesh` starts the 3D view with it hidden.
`--source-grid` or `H` shows a textured, top-down plane in direct DAT tile-grid
coordinates, with one world unit per cell. A bounded runtime sweep rendered
all 35 confirmed A–G resources and
uploaded source-tile textures, downsampling large maps per tile to stay within
the texture-size bound. This navigable source map does not claim the original
terrain, scene geometry, or tile-to-world transform. The heightfield placement
and face-to-road fit remain inferred; the viewer samples the decoded texture
on face geometry when the fit reaches F1 0.30. The fitter tries three
near-neutral road-color masks; the
two broader masks recover the nine resources that failed the original mask, so
all 35 confirmed A-G stages now have an accepted inferred registration. A weak
fit still leaves diagnostic faces. This does not recover original UVs. An
earlier inventory captured 50 static selector-table candidates; the current
viewer intentionally exposes only the 35 owner-confirmed Liga A–G stages, five
per Liga, as resources 0–34.
Resources 0–2 use observed cameras. Resources 3–34 start at the viewport with
the most referenced DAT tile cells, with ties favoring the whole-map centroid;
these navigation starts are not claimed as original cameras. All 35 starting
views currently have complete tile references and no uncovered black pixels.
The raster supports keyboard and mouse-drag panning, plus view-centered zoom.
`O` or `--overview` shows the whole-map decoded RGB565 tile texture at a
bounded 16/8/4/2/1 pixels per cell, with the detail viewport outlined; clicking
a cell recenters the raster. Empty pattern references and unpopulated map cells
have separate diagnostic colors. This is a navigation aid, not an original
render mode. One A1 snapshot at the generic scene-array call site contained the
selected vehicle renderer in type 0 and empty types 1–4. This is one sampled
frame and does not establish whether scenery is submitted on another path.
The next 3D fidelity step is to recover the DAT tile-to-world/camera transform.
The compositor gets the palette parameter from resource header word 2 and
uses the captured RGB565 masks. For
course 0 at camera `(5143,1925)` and resources 1 and 2 at
`(5751,2261)` and `(5914,1463)`, it matches each captured 640×460 background
target at 294,400/294,400 RGB565 pixels after the cumulative prefix fix.
An active-race capture at the first generic scene call has a 640×460 background
crop identical to the earlier original course-0 target. This confirms the tile
raster as the visible road/terrain layer in one race state; the car, HUD, and
full scene remain open. A raw-resource-`0x02` trace first captured four type-2 records in
`+0x1ac08` and reached `FUN_0043a090` on the main scene target, with no net
change from its first sampled polygon. Follow-up run
`20261106T153326Z-2975014` captured the exact queue head and a later polygon
store changing one main-target RGB565 word at `(305,225)`, from `0x93ec` to
`0xc52b`. This confirms one changed store through that object-render path for
the sampled state. Static x86 analysis now ties the node pointer/index to slot
3 of an 80-entry race-owner runtime table initialized and updated with race
entities. The entry's exact visual type and asset/material dependency remain
unknown, and no full target image was captured. This path does not identify
static course scenery. Liga A's five stages map in order to DAT resources
0–4. Five Liga B selector states are captured, and race/read evidence
correlates all five states in order with resources 5–9 through complete
post-confirmation DAT entry reads. Liga C stages 1–5 now correlate to candidate
resources 10–14 from labeled selector previews and complete post-confirmation
DAT entry reads. Five Liga D selector previews and post-confirmation race/read
runs correlate stages 1–5 with complete resources 15–19. Five Liga E
preview/race/read runs correlate stages 1–5 with complete resources 20–24.
All five E isolation smokes and pre/post asset hashes passed; each complete
resource read had zero failed reads. E stages 1, 2, and 4 returned unresolved
status 1, while stages 3 and 5 returned 124 at the deadline. Five Liga F and
five Liga G preview/race/read runs correlate stages 1–5 to complete resources
25–29 and 30–34. All ten F/G isolation smokes and pre/post hashes passed with
zero failed reads; F3 and F4 logged X11 `BadWindow` at shutdown; F stages 1–3 and all G
stages returned unresolved status 124, while F stages 4–5 returned status 1.
The first F5 attempt was excluded
because it remained at the main menu; the delayed-start rerun is the accepted
evidence. Thirty-five qualitative original/native panels cover exactly five
stages in each Liga A–G; repeated selector-preview frames show one animated
circuit, not extra stages. Four supplemental resource-2 captures and one
stage-2 camera-aligned comparison are attached to Draft PR #10.
Liga A stages 1, 4, and 5 show shared road/terrain
content at the native viewer's default camera, while stages 2 and 3 have
visible road/scenery omissions there. The targeted stage-3 comparison above
uses its observed race camera and does not include car, HUD, or dynamic objects.
Liga B stage 1 misses volcanic terrain and the race gantry in the native raster;
stages 2–5 show shared road or terrain features. Liga C stages 1–5 have
qualitative matches for road, terrain, curbs, and the snow scene, with the
native and original cameras showing different sections. A bounded no-debug selector
traversal shows Liga A through Liga G in sequence with the
double-right control. Three further presses at G leave the visible label
unchanged. Two `Zufall` samples show Liga F; confirming the repeated sample
loads candidate 28 (F stage 4). An extra `>>` at G followed by confirmation
loads candidate 30 (G stage 1). A fast ten-click `>` probe still showed Liga G
and loaded candidate 34 (G stage 5); one-second spacing does not establish
that every click registered. Liga D stages 1 and 3 share snow, stage 2's
native raster is mostly unfilled, and stages 4–5 share green terrain, fencing,
or road details in qualitative comparisons. Liga E stages 1–5 share road and
terrain features including bridge/railings, snow/ice, foliage, curbs, and
volcanic terrain.
Liga F stage 1 misses most of the original road and stage 5's native raster is
mostly unfilled; F stages 2–4 share road or terrain features. Liga G stages
1–5 share road, snow, curb, volcanic, or desert features. Static ordinary row
7 contains five distinct candidates, IDs 35–39, repeated in slots 5–9, but is
not mapped to a visible category or runtime selection. Per owner confirmation,
each Liga has five stages. The owner describes Moon as special Liga H,
reachable only after deep campaign progress; that route remains unverified.
The pinned EXE maps localized string-table key `0xbf` to `Season: Moon` /
`Saison: Mond`; separately, `FUN_0041b140` requests DAT resource IDs
`0xbe`–`0xc1`, and its caller `FUN_0041ac40` also queries the row/slot
candidate. This numeric overlap is not a verified mapping. The row-7 handler
branch, row-8 boundary, and desaturated row-7 previews are static leads, not
proof that row 7 is Moon or unlocked. Continue tracing all categories and
modes, then seek isolated campaign runtime evidence for row 7. One direct
lookup sample for Liga G stage 1
observed row 6, slot 0 returning candidate 30; other live stages and row 7
remain unsampled. Per owner confirmation, each Liga has five stages, matching
the five distinct table
triples per ordinary row. The full
triples repeat in slots 5–9, while one handler indexes ten positions per row;
the duplicate half's role is unresolved. A no-input capture shows that the
blue route highlight animates; input-stepped five-stage sequences and
race/resource correlations map Liga A through Liga G to candidate resources
0–4, 5–9, 10–14, 15–19, 20–24, 25–29, and 30–34, respectively.

A stable-window selector run (`20261106T030414Z-2746599`) sent five further
`>>` presses while the visible label remained Liga G. A later direct lookup
trace (`20261106T035826Z-2790066`) observed row 6, slot 0 returning candidate
30 when G stage 1 was first reached. After the five extra presses,
confirmation read candidate 30 in full. This route did not expose row-7
candidate 35; alternate selector paths and other live row/slot values remain
unverified.

Static analysis now connects the 28-byte course-face table to vehicle
collision and ground-contact queries: `FUN_004117c0` gathers candidate faces,
`FUN_00412190` tests ground contact, and `FUN_00412ad0` checks movement against
face edges. The ground path falls back to the separate height grid.
`FUN_0040ab00` also uses course-face vertex indices while updating entity
transform state. A distinct static model path prepares five typed object
arrays, builds three scene lists, and rasterizes queued type-0 geometry with
indexed textures. Neither that path nor the captured generic-scene body
establishes a course-face draw consumer. Six no-input active-race list
samples contain the same 198-vertex/318-face vehicle-like mesh at the same
pose; one is attributed to DAT 261 (row 2, variant 8). Its mesh tables are
separate from the course object's 268 vertices and 270 faces. A 2-second Up
sample captured a vehicle-like node at a different position and angles. A
separate 10-second Up run captured four type-2/group-0 nodes in list
`+0x1ac08`, with renderer fields 3, 2, 1, 0; their resource source and visual
role are unknown, and GDB later asserted. A clean 10-second Up trace captured
one vehicle-like node at another pose and null heads in the other two lists.
These cross-run observations are not same-run pose deltas or native-viewer
matches. In the Liga G stage 1 route, run
`20261106T071148Z-2843693` observed raw course resource 30 and zero AL returns
at both tile-render gates before the generic pass. The indexed coordinate
deltas checked by both helpers were zero. `FUN_00441740` sets them to current
minus saved per-index coordinates, so this no-input frame skipped tile redraw
at an unchanged position; the x86 branches returned before the DirectDraw lock
wrapper. The pre-generic target already contained the road, bridge, volcanic
terrain, barriers, and gantry before the generic vehicle pass. The initial
saved-coordinate state and first target population are unobserved. A resource-0
pre-race sample still had zero point samples. Thus
collision/query use is established, while exclusive role, a live non-empty
face selection, scenery submissions, and a course-face raster path remain
open.

- [x] Trace `FUN_0041dd00` → `FUN_0044c6f0`, the spatial consumers, and the
      visible background path through `FUN_0044bd80` and the tile helpers.
- [x] Capture one original course raster, tile pattern, decoder prefix,
      working-color buffer, and lookup table in isolated Wine/Xvfb.
- [x] Add a bounded portable pattern-bitstream decoder and synthetic tests;
      match its first 256 output words against one runtime buffer.
- [x] Implement working-color expansion and the full-tile RGB565 rasterizer;
      match the 768-byte working buffer and 256 output pixels for one runtime
      tile.
- [x] Reconstruct the default 4×4 palette swizzle from `FUN_00406990`, prove
      its call from the owner constructor, and match all 16 helper dwords with
      a runtime capture.
- [x] Generate the 128 KiB pattern lookup using the constructor swizzle and
      captured course parameter, resolve the RGB565 channel masks to the six
      pixel-format fields, and compare every output byte with one runtime
      state. Course-parameter wiring, other display formats and auxiliary
      metadata remain open.
- [x] Implement clipped RGB565 surface composition and match all 99 visible
      pixels from one top-left edge tile against the captured course target.
- [x] Record 50 static selector-table candidate IDs; add a hash-gated optional
      map/geometry audit. Five stages each in Liga A through Liga G map to
      candidate resources 0–4, 5–9, 10–14, 15–19, 20–24, 25–29, and 30–34;
      category count and other
      mappings remain unresolved.
- [x] Extend the native viewer to browse candidate IDs 0–39 and 41–50 and
      capture a partial tile raster for each at the shared default camera.
      This verifies loading/render invocation only; UI mapping and original
      comparisons remain open.
- [x] Decode the 512-row map bounds and flattened tile-pattern offsets; audit
      all 50 candidates and match two course-0 map cells to runtime captures.
- [x] Trace the course-face grid/sample path and active vehicle collision and
      ground-contact consumers; compare the query path with generic scene
      dispatch. This is static evidence; no live non-empty candidate/face pair
      or course-face draw call is established.
- [x] Capture a no-debug active-race frame near the start area and one
      active-race `FUN_0044c0c0`/scene-queue entry; attribute the sole queued
      mesh to DAT 261 (row 2, variant 8) from geometry and material comparisons.
- [x] Capture a validated 2-second Up input and a later active-race scene
      queue: the vehicle-like node pose differs from the stationary sample,
      while the other two sampled scene lists remain empty (run
      `20261106T044427Z-2804639`). This is a cross-run pose observation, not
      a native-viewer match or full-scene comparison.
- [x] Verify five Liga A selector states and map stages 1–5 in order to
      resources 0–4; preserve original race captures and attach qualitative
      native comparisons for all five. Live row/slot fields remain unsampled.
- [x] Capture five Liga B selector states and correlate all five stages in
      order with complete DAT resources 5–9 after race confirmation; attach
      qualitative comparisons. Live row/slot fields remain unsampled.
- [x] Capture five Liga C selector states and correlate all five stages in
      order with complete DAT resources 10–14 after race confirmation; attach
      qualitative comparisons. Live row/slot fields remain unsampled.
- [x] Capture five Liga D selector states and correlate all five stages in
      order with complete DAT resources 15–19 after race confirmation; attach
      qualitative comparisons. Live row/slot fields remain unsampled.
- [x] Capture five Liga E selector states and correlate all five stages in
      order with complete DAT resources 20–24 after race confirmation; attach
      qualitative comparisons. Live row/slot fields remain unsampled.
- [x] Capture five Liga F selector states and correlate all five stages in
      order with complete DAT resources 25–29 after race confirmation; attach
      qualitative comparisons. Live row/slot fields remain unsampled.
- [x] Capture five Liga G selector states and correlate all five stages in
      order with complete DAT resources 30–34 after race confirmation; attach
      qualitative comparisons. One direct lookup confirms row 6 / slot 0 for
      stage 1; the remaining live stages and row 7 are unsampled.
- [ ] Extend the selector/campaign inventory beyond confirmed Liga A–G.
      Moon/Liga H and unverified selector rows are deferred from this pass by
      the owner's scope instruction.
- [ ] Connect the observed vehicle pose and render data to the native course
      background, and inspect additional queue states for separate scenery.
- [ ] Capture a non-empty live point/face sample and trace additional queued
      objects to their source resources; establish whether another path
      rasterizes the course face table or separate course scenery.
- [x] Connect the parsed course parameter to pattern lookup, use the captured
      RGB565 masks, and display the partial course raster. Add a navigable
      direct DAT tile-grid plane and a textured-heightfield preview with the
      inferred map placement marked as unknown. The viewer opens on the
      camera-aligned raster; `V` enters the inferred low-angle textured view
      and `G` switches to survey. Both 3D camera presets remain inferred. Link
      moved terrain-camera positions back to their raster location; keep the
      DAT face surface labeled diagnostic because its original draw role and
      UV transform are not established.
- [x] Add centered raster zoom and mouse-drag panning with zoom-aware screen
      movement, track-camera reset, and native SDL input handling.
- [x] Resolve the resource 0–2 captured-background differences by applying
      cumulative prefix destinations; all three targets match 294,400 pixels.
- [ ] Compare more camera and clip states across the remaining Liga A–G
      stages and display formats.
- [x] Record the owner-confirmed five-stage count for each Liga and label the
      repeated Liga A preview captures as animation of one circuit, not extra
      stages.
- [x] Capture the Liga A stage-3/resource-2 raster camera and clipped redraws;
      compare its pre-generic background with the native compositor at
      `(5914,1463)`. The corrected visible 640×460 comparison matches all 294,400
      RGB565 pixels.
- [x] Pass the full local `dev` 30/30 and graphics-free `core` 27/27 gates for
      the current changes, including viewer navigation coverage and docs
      validation.
- [x] Update the existing Draft PR #10 with the current evidence and preserve
      its Draft state.

See the [course-world format](../formats/ASPHALT-DUELL-COURSE-WORLD.md),
[course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md),
[selector candidate inventory](../analysis/evidence/MCR-07-TRACK-INVENTORY.md),
and [viewer guide](MCR-07-TRACK-WORLD-VIEWER.md). The next implementation step
is to connect the first static scenery object with an identified DAT resource,
transform, and texture/material path. All 35 A–G stages now have an accepted
inferred face-to-road fit, though it does not recover the original UV transform.
The sampled type-2 node belongs to a car-associated runtime table and has no
identified visual asset or material; the indexed face table is established on
collision and spatial-query paths only. Keep the viewer and subsequent camera
work within the confirmed A–G stages; the owner-described Moon track is deferred
from this pass.

## MCR-08 — Native race scene (complete: static A1 scope)

- [x] Compose the existing course raster and vehicle render data in one
      diagnostic native window, with Liga A–G and eight vehicle rows selectable.
- [x] Record the bounded type-0 queue projection and test its arithmetic in a
      graphics-free helper.
- [x] Capture and replay one A1 queue point and scene-camera relationship from
      a common original scene call.
- [x] Recover and replay the captured A1 body and zero-angle wheel projection,
      retaining the inspection orbit as a diagnostic.
- [x] Compare the captured stationary A1 composition, integrate its course-run
      shading and ground footprint, and document remaining fidelity differences.

Other track and vehicle selections reuse the captured A1 view diagnostically;
their original race poses are not verified. Original per-face lighting and
visibility are not fully reconstructed, and full-frame parity remains a pending
fidelity item. See [MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md).

## MCR-09 — Drivable A1 reconstruction (native slice complete; follow-up in progress)

- [x] Trace the pinned build's DirectInput-to-driver path and establish the
      requested 120 Hz race-update target from x86 instructions.
- [x] Add a graphics-free, fixed-step vehicle model and deterministic,
      tick-indexed replay with checkpoints.
- [x] Add focused keyboard driving to `mcr_race_viewer` for canonical A1/DAT
      261: acceleration, coasting, braking/reverse, steering and reset.
- [x] Follow the vehicle with the course raster; update the body projection,
      wheel pose and shadow during movement while preserving the static A1
      projection regression.
- [x] Capture a bounded original Up-input run, a native driving sequence,
      replay output, reset restoration, and focused raster/projection tests.
- [x] Record remaining compatibility limits and keep MCR-10 collision and race
      rules outside this slice.
- [x] Add an instrumented 30-step/250 ms fixed-step bound, latency/accounting
      diagnostics, and version-2 replay reset events while preserving v1 reads.
- [x] Reproject the immutable captured shadow around the captured body anchor
      and retain the MCR-08 stationary footprint checks.
- [x] Profile scanline setup, face rasterization, RGB565 resolve/conversion,
      upload, GPU draw intervals and presentation; add exact RGB565 conversion
      and unused-buffer fast paths.
- [x] Attempt three bounded numeric original-state captures and verify
      movement field widths from canonical x86 instructions. A direct-entry
      player-filtered hardware breakpoint reached the A1 race but did not return
      a live driver value before its deadline.
- [x] Run the Release 7,200-tick replay without captures at 640×460 and
      1280×800, then complete a 60-second isolated llvmpipe live-input run with
      no dropped steps or clamped frames. These are software-renderer results.
- [x] Measure the Release render path on Iris Xe and run the live 120 Hz
      scheduler for 60 seconds with tick-indexed replay input: all 7,200 steps
      processed with no drops or frame clamps. This used an offscreen OpenGL
      context and does not measure keyboard response or display pacing.
- [x] Remove stale packed pixels from sequential vehicle frames and add a
      multi-pose renderer regression with shadow disabled and enabled.
- [x] Anchor vehicle and shadow rotation to the projected DAT axle midpoint;
      use the DAT axle span for wheelbase, the DAT radius-to-axle-span ratio for
      tire radius, and a short fixture covering acceleration, both turns,
      steering release and reset.
- [x] Trace the pinned renderer's per-face normal gate and average-depth
      painter order, replace the unsupported projected-near tire selector and
      race-frame Z test, and check stationary plus driven native 360° poses.
      The `FUN_00416470` group transform follows the traced Z-pivot, X-spin,
      odd-group X-reflection and front-pair Z-steering order. Cropped stationary
      side poses retain one substantial wheel group per axle using a 40-pixel
      owner-area heuristic. The former driven 20° three-group result came from
      using raw DAT byte +31 instead of the runtime face marker; correcting it
      restores the body in that frame. The native driven turn leaves the road,
      and original rotated-pose behavior remains unverified. Compare
      full-clear/direct-overwrite timing
      on Xvfb and Iris Xe paths; Xvfb is a virtual window, not physical display
      validation.
- [ ] Capture a frame-matched original/native side and oblique pose before
      claiming rotated wheel visibility or full vehicle-image parity. The
      available original captures show two tires but use different poses and
      cameras, and the bounded runtime trace produced no numeric state sample.
- [ ] Complete the owner's manual handling, curve-following, shadow and
      keyboard review before recommending merge.

The native slice is playable and deterministic for identical fixed-tick input
sequences, with internally consistent projection and vehicle reference
geometry. The maximum-steer full-turn diagnostic leaves the A1 road; it does
not verify curve following. Original movement constants, driver coordinate units, configured key
slots, and moving-pose/camera state have not been calibrated. Only the original
forward-input case has a controlled runtime observation; braking, reverse and
steering behavior remain native approximations pending numeric same-run
reference samples. The follow-up remains in Draft until the owner has reviewed
the playable Release build on the target hardware. See
[MCR-09 vehicle-dynamics evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md).

## MCR-11 — Executable inventory and preservation audit (complete foundation)

- [x] Deterministic headless Ghidra 12.2 export of every recognized function,
      including imports, thunks, callers/callees, reference counts, body ranges
      and unresolved indirect transfers.
- [x] Mutually exclusive primary classification with evidence rules and
      confidence; 169 game-region candidates remain explicitly unclassified.
- [x] Independent binary-understanding, implementation and fidelity dimensions
      with whole-executable, application-function, FUNCTION_MAP and curated
      race-path denominators.
- [x] Machine-readable reconciliation against `docs/FUNCTION_MAP.md` without
      adding generated rows to the curated map.
- [x] Recognition-gap report: 48,253 code bytes outside function bodies, 45
      prologue candidates, and evidence-confirmed WndProc/menu routines outside
      the recognized set.
- [x] End-to-end single-player race-path map and prioritized MCR-11 shortlist.
- [x] `--check` verifies every committed generated artifact against a fresh
      recomputation and fails on missing, stale or hand-edited output.
- [x] Explicit adjudication of the three conflicting FUNCTION_MAP statuses;
      conflicts without an adjudication fail validation and cannot inflate
      implementation coverage.
- [x] Fidelity coverage separates direct bounded/runtime evidence, indirect-only
      evidence, strong whole-routine equivalence and known divergences while
      retaining `verified_any` as a documented union.
- [x] Lightweight inventory maintenance levels and regeneration rules are part
      of `AGENTS.md`, `WORKFLOW.md` and `analysis/inventory/README.md`.

**Exit:** reproducible inventory, exact category reconciliation, representative
function checks, documented uncertainty and a draft PR. Remaining gaps are
future priorities, not blockers. See
[EXECUTABLE-INVENTORY.md](EXECUTABLE-INVENTORY.md),
[PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md) and
[RACE-PATH-MAP.md](RACE-PATH-MAP.md).

## MCR-12 — Offline solo Fun modes (merged in PR #22)

MCR-12 covers one human, offline, three Fun modes and eleven tracks.
MCR-13 extended combat coverage. MCR-14 verified that the ordinary
Fun constructor creates only human participants. Additional local
humans, networking and broader combat fidelity remain open.


- [x] Map all eleven Fun selector entries to canonical DAT worlds 41–51.
- [x] Launch Deathmatch, Capture the Flag, and Keep the Flag from the local
      frontend without a network service; enter and return in the same process.
- [x] Add portable score, timer, countdown, candidate, contact, crossing, and
      respawn state with focused tests.
- [x] Verify all 33 mode/world launches with one human, resource/mode checks,
      movement, and same-process return; exercise flag capture and Keep scoring
      through opt-in real-contact QA fixtures.
- [x] Feed flag candidate sampling from the ordered decoded face-grid cell
      references, preserving duplicates and the static 400-reference cell
      bound; asset tests compare every source cell on worlds 41–51. Complete
      original candidate-list parity remains open.
- [x] Capture and replay one target-guided natural world-41 CTF pickup, capture
      score and replacement cycle. The native test compares the captured
      pickup and final crossing boundaries, not a continuous driving trace.
      See [objective evidence](../analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md).
- [x] Capture the original one-minute CTF timer through natural expiry and its
      one-player Results panel; compare the terminal timer sequence against the
      native session test. See [timer evidence](../analysis/evidence/MCR-12-FUN-TIME-LIMIT.md).
- [x] Capture five target-guided natural world-41 Keep runs, including pickup
      and thirteen periodic awards in one run; native samples check contact and
      repeat the thirteen-interval cadence. This is not a full trajectory replay. See
      [Keep evidence](../analysis/evidence/MCR-12-FUN-NATURAL-KEEP.md).
- [x] Observe one later original Keep periodic award from a prepared score-14
      baseline after the original pickup. The counter reaches zero at tick 739;
      the original awards score 15 at tick 740. Extend the native regression
      through fourteen intervals. This does not establish an uninterrupted
      natural fourteenth periodic award. See
      [late-score evidence](../analysis/evidence/MCR-12-FUN-KEEP-LATE-SCORE.md).
- [x] Record both prepared and target-guided natural world-41 Keep carrier
      loss. In the natural run, health crosses below zero, the original clears
      the carrier and replaces the objective on the next update, then restores
      an active full-health vehicle after 120 updates. Native tests cover score
      preservation, objective availability and the 120-update vehicle timer;
      one canonical-asset replay also matches the natural replacement XYZ from
      the captured pre-loss RNG state. The call site, other worlds and full
      trajectory parity remain open. See
      [carrier-loss evidence](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md).
- [x] Implement the captured ID-3 Missile row's zero-spread launch, horizontal
      velocity-magnitude input and capped acceleration in the native projectile
      world, then verify purchase-to-fire integration in the native world-41
      frontend fixture, including prepared Ammo Up contact after firing. The
      first seven native projectile samples now match an original world-41 shot
      at ticks 504–510. A native synthetic-edge regression also checks expiry
      for the non-reflecting ID-3 row. See
      [Missile evidence](../analysis/evidence/FUN-MISSILE-ACCELERATION.md).
- [x] Capture the tick-570 ID-3 expiry cause: a post-call hook shows signed
      lifetime changing from 32701 to -1 inside `FUN_00412ad0` as the active
      count falls to zero. The route wrapper rejected one redundant intro click;
      later route inputs completed and the race trace was captured.
- [x] Capture post-call ID-3 XYZ at tick 570 and compare the edge event against
      the canonical world-41 asset: pinned x86 rewinds the projectile to the
      segment-edge intersection, and native replay matches the tick and XY.
      The integrated native path also matches original Z through tick 569;
      exact contact state and face/edge are not logged in the native replay. See
      [Missile evidence](../analysis/evidence/FUN-MISSILE-ACCELERATION.md).
- [x] Implement the bounded ID-8 Disruptor projectile row and static persistent
      hit behavior. Pinned x86 records each participant bit and expires a shot
      on vehicle impact only when definition byte `+0x07` is nonzero; captured
      ID 8 has that byte clear. Native tests cover two-shot firing, persistence
      and suppression of repeated hits. One original stationary ID-8 launch matches
      both native slots through tick 510; impacts remain unobserved. See
      [Disruptor evidence](../analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md).
- [ ] Resolve ID-3 contact Z and edge identity, then compare vehicle impact,
      damage attribution and Ammo Up pickup behavior against the original.
- [ ] Observe an uninterrupted natural Keep award beyond the thirteenth
      periodic point; compare other carrier-loss causes and worlds, and
      score-limit finish guards against original traces.
- [ ] Verify multi-participant timer ties, the final runout-to-zero update,
      pause/resume, and flag placement across representative worlds.

**Exit boundary:** all native launch and interaction paths are testable. The
one-player CTF minute timer, Results panel, one target-guided natural CTF
objective cycle, thirteen natural Keep periodic awards, one later periodic
award from a prepared score-14 baseline, and both prepared and natural Keep
carrier-loss/replacement sequences now have original-runtime evidence. One
natural run also observes a 120-update respawn. An uninterrupted natural award
after the thirteenth, other destruction causes and worlds, objective parity,
ties and the remaining result/exit paths are still open, so Fun rule
reconstruction remains explicitly partial.

## MCR-13 — Combat and equipment (merged in PR #23)

See the [parity matrix](../analysis/evidence/MCR-13-PARITY-MATRIX.md)
for the acceptance items still open and the later oracle windows.

## MCR-14 — Native CPU opponents and Versus

Merged in PR #25. See individual successes and failures in the [CPU matrix](../analysis/evidence/MCR-14-CPU.md).

- [x] Identify baseline, prior certification and scripted P1 substitution.
- [x] Verify normal setup, difficulty consumers and the finish return path. Original cancel remains open.
- [x] Compare original and native observations offline for the first driving opponent.
- [x] Complete a live lap with interaction and finish before extending the roster.
- [x] Connect single-human Versus through results and consecutive sessions on course 0.
- [x] Finish all 35 native courses on each difficulty and compare a course 4 holdout.
- [x] Exercise counts 0–7, model and upgrade samples, default and maximum settings.
- [x] Compare [additional seeds](QA-HARNESS.md#same-seed-versus-comparisons), seven CPUs through tick 4000 and a CPU-winning rematch.
- [x] Verify [Fun eligibility](../analysis/evidence/MCR-14-MODES.md#fun-modes-and-cpu-eligibility). The shared constructor has no CPU participants.
- [x] Compare paired menu, race and result frames. Check [regressions and crowded runs](../analysis/evidence/MCR-14-CPU.md#audit-validation).
- [x] Verify unfiltered certification on the implementation commit (74/74, including 11 strict repeats).
- [x] Prepare the draft review with paired evidence and owner play instructions. Verify publication and the exact head in the PR report.

### Simulation verification priority

Use the [opponent readiness checklist](QA-OPPONENT-READINESS.md)
and [suite](QA-HARNESS.md#run-a-comparison-suite) for the handoff.

1. Preserve the [physics, recovery and shared-state checks](../analysis/evidence/QA-STATE-ORACLE.md).
   Run affected cases on each behavior edit. Certify new mappings with
   independent captures and negative controls.
2. Preserve the Easy course-0 [recorded boundary](QA-HARNESS.md#recorded-versus-decisions)
   and recheck [offline and live decisions](QA-HARNESS.md#native-versus-controller)
   at all three levels. Keep recorded commands in control during diagnosis.
3. Keep the late full-grid and rematch cases. Extend the natural
   recovery, Jumpjet and repeated-purchase samples before using shared
   decisions in Championship. Track audio and rendering separately.

## Championship

MCR-15 connects Single Player New and Load and the offline local route
for one through four drivers. Both share the Championship session, race
coordinator and settlement with stable participant identities. The
[comparison matrix](MCR-15-CHAMPIONSHIP-REPORT.md#coverage-matrix-v2)
covers all three difficulties, independent inputs, full race ledgers,
promotion and elimination. [Complete seasons](MCR-15-CHAMPIONSHIP-REPORT.md#uninterrupted-campaigns)
cover solo and local wins and losses with two, three and four local players.
Original replays from earned H saves also cover solo defeat.
The two modes share movie playback. Network transport remains outside this milestone.

The [direction-warning investigation](../analysis/evidence/MCR-15-DIRECTION.md)
reproduced the incorrect warning on an archived full-grid build. The
owner confirmed its resolution. X11 and private two-output Wayland
checks retained the same native window on the sampled transitions.
The owner's physical monitor arrangement remains unverified.

See the [MCR-15 handoff](HANDOFF.md#where-to-start-championship)
and [session contract](../include/mcr/app/race_session.hpp) for current entry
points and constraints. Detailed comparisons live in the
[Championship evidence](../analysis/evidence/MCR-15-ROSTER.md) and the
[comparison guide](COMPARISON.md).

## MCR-16 — Native LAN multiplayer

- [x] Reproduce desktop roles, Ready and host quit in the
  [isolated pair](../analysis/evidence/MCR-16-NETWORK.md).
- [x] Validate portable session state, compatibility and the wire codec.
- [x] Exercise production LAN discovery, Join and the live frontend.
- [x] Finish A1 with two humans, settle once, rematch and swap hosts.
- [x] Verify [live 2+1, 4+4 and three-peer races](MCR-16-LAN-REPORT.md#live-versus).
- [x] Compare every observed tick of two original two-driver finishes.
- [x] Verify host and guest departure, hangs and process loss with [recovery](MCR-16-LAN-REPORT.md).
- [x] Exercise both limit types, scoring and rematches in [each network Fun mode](MCR-16-LAN-REPORT.md#live-fun-modes).
- [x] Complete network Championship through qualification, elimination and the ending.
- [x] Compare independent processes and release applications under delay.
- [x] Verify the offline certification matrix: 148 of 148 cases,
  `certified=true`, after recording the Moon originals again.
- [x] Observe and follow the [host elimination](../analysis/evidence/MCR-16-NETWORK.md#host-fails-to-qualify) route ([D-51](DEVIATIONS.md)).
- [x] Make guests follow the eliminated host's Game Over OK (rules 5);
  an original guest leaving first remains unobserved.
- [x] Play Versus, Deathmatch and Championship between [two physical machines](MCR-16-LAN-REPORT.md#two-physical-machines).

Linux is the first target. Native peers exchange game commands. The
original remains a reference, with no DirectPlay compatibility requirement.

## MCR-18 — Desktop packages and Windows–Linux LAN

In Draft PR #30. See the [MCR-18 report](MCR-18-DESKTOP-REPORT.md).

- [x] Build relocatable, reproducible Windows x86-64 and Linux x86-64
  packages (glibc 2.39 floor) with player instructions and notices.
- [x] Find game data and per-user profiles outside the checkout; show
  every searched folder when data is missing.
- [x] Make the simulation's arithmetic identical across compilers and C
  libraries ([D-54](DEVIATIONS.md), [determinism note](../analysis/evidence/MCR-18-DETERMINISM.md)).
- [x] Admit only builds with the same arithmetic fingerprint (protocol 2).
- [x] Play Versus, Fun and Championship between Linux and Windows (Wine)
  with either one hosting; recover from disconnects.
- [x] Certification 148 of 148 (`certified=true`); identical tool output
  between the Linux and Windows builds.
- [x] Run the headless simulation on Android arm64-v8a under qemu.
- [x] Run the asset-free tests on native Windows and on Intel and AMD
  CPUs in GitHub-hosted CI; Intel and AMD fingerprints differ.
- [x] Play on native Windows and race Linux over the LAN (owner, 2026-12-19).
- [ ] Run on an Android device.
- [x] Let Intel and AMD machines play together: LAN races use one portable
  arithmetic ([evidence](../analysis/evidence/LAN-PORTABILITY.md)).
- [x] Race an Intel against an AMD computer, with either one hosting.

## MCR-19 — Launcher, installation and updates

- [x] Display contract shared by the launcher, `display.cfg` and the command
      line; one scaling step for SDL and GL.
- [x] Native launcher and setup program for Windows and Linux with verified,
      independent copies of the player's files.
- [x] Repair, side-by-side versions, trial starts, rollback and launcher
      self-update.
- [x] Signed feed with channels, key rotation and replay protection, and the
      tool that produces it.
- [x] Release workflow, GitHub Pages feed and signing procedure
      ([release guide](RELEASING.md)).
- [ ] A Windows code-signing certificate, if wanted.
- [ ] Controller handoff and external DS4 USB follow-ups (see
      [known controller issues](ENHANCED.md#known-controller-issues-and-backlog)):
      the launcher fix releases `SDL_INIT_GAMEPAD` / `/dev/hidraw*` while the
      game runs, preventing launcher/game HID contention, **but does not fix**
      the external `~61.4 s` USB packet-counter freeze observed on a tested
      DualShock 4 (`054c:09cc`, `hw_version=0x00006404`,
      `fw_version=0x00007008`) under Linux `hid-playstation` + `xhci_hcd`.
      Remaining backlog: confirm the freeze with no SDL3/game process open,
      compare against a USB 2.0 hub or Bluetooth, and validate launcher
      gamepad re-acquisition on native Windows.

Later work, outside this milestone: higher internal resolution, alternate
artwork and mods. [ARCHITECTURE.md](ARCHITECTURE.md#picture-and-window)
describes the two boundaries that were prepared for them.

## M2 — Native vertical slice (weeks)

These early planning categories overlap the detailed milestones above.
Check the [handoff](HANDOFF.md) for the current implementation and the
[comparison guide](COMPARISON.md) for the evidence required to close them.

- [ ] Reconstruct the canonical intro and complete frontend, then connect it
      to the native race lifecycle. A hash-pinned isolated run selects English
      in the `StartUp.exe` combo and launches with `/s:0`. Native startup now
      decodes and plays English DAT entry 358 with its paired PCM, supports
      key/mouse skip and natural Main transition, and passes full-entry frame
      decoding plus private-Xvfb skip/natural-end checks. The native English
      UI implements the mapped menu routes and same-process Time Trial
      pause/cancel/re-entry. The [UML route map](FRONTEND-STATE-GRAPH.md)
      records observed routes and unresolved original controls. Drivers, options
      and course records persist locally. MCR-15 Single Player and local
      split-screen Championship reach the final Moon outcome. The
      [goal report](MCR-15-CHAMPIONSHIP-REPORT.md) records uninterrupted race
      comparisons, earned promotion saves, independent repeat coverage and
      remaining rendering, audio and physical placement checks. See the
      [investigation evidence](../analysis/evidence/FRONTEND-INVESTIGATION.md)
      and [intro decoder evidence](../analysis/evidence/FRONTEND-INTRO-DECODER.md).
- [x] Add SDL3 window, event, keyboard, and mouse handling for the MCR-05
      vehicle viewer. The race loop now uses a fixed clock and SDL audio.
- [x] Select OpenGL 3.3 Core for the MCR-05 viewer in ADR-0002; full native
      frame-render parity remains unverified.
- [x] Add viewer camera/projection and direct DAT vehicle display. Track and
      scene rendering are implemented with known [gaps](DEVIATIONS.md).
- [ ] Reconstruct car controls, collision, steering and track boundaries.
- [ ] Build deterministic, fixed-timestep replays for matching reference runs.

**Exit:** native Linux build runs a single authentic track/car, accepts input,
finishes a lap, and produces comparable reference traces.

## M3 — Gameplay parity (weeks to months)

- [ ] Race state, lap/checkpoint logic, opponents/AI, physics tuning.
- [ ] Combat/weapons, pickups, damage, menu flow, saves and progression.
- [ ] Audio, split-screen and optional network features only when scoped.
- [ ] Compare position, timing, race results and other measured outputs with
      reference captures; track differences explicitly.

**Exit:** a playable, repeatable Linux port with documented deviations.

## M4 — Mods and content tools (weeks, after stable loaders)

- [ ] Versioned human-readable manifests for maps, cars and mod dependencies.
- [ ] Virtual filesystem precedence: base game, selected mods, user overrides;
      validate paths and avoid arbitrary script execution by default.
- [ ] Track and vehicle import/export, preview, validation and error messages.
- [ ] Package a **redistributable** free test track/car to exercise the mod API.
- [ ] Data migration and mod compatibility tests across releases.

**Exit:** user-created maps and cars load without rebuilding the engine.

## M5 — Release and preservation (ongoing)

- [ ] Reproducible Linux build and packaging (initially Arch, then other distros).
- [x] Clear instructions for supplying one's own original assets locally.
- [ ] Licenses and provenance review before publishing code or artifacts.
- [ ] Automated regression suite and sample mod documentation.

## Critical risks / mitigation

| Risk | Mitigation |
| --- | --- |
| Unknown archive or model format | Work from a small verified sample and bounded parser |
| Decompiler inference is wrong | Instruction/RVA evidence + observable cross-check |
| Old frame-based/fixed-point mechanics | Preserve precision, tick order, RNG, and golden tests |
| Renderer mismatch | Decide after original API import/runtime inspection |
| Original runtime cannot start in Wine/VM | Preserve the static baseline; investigate the canonical build in an isolated environment if authorized |
| Intellectual-property concerns | Separate local assets from redistributable code/tools |

**Prioritize M0 → M1 → one thin M2 slice.** Do not simultaneously rewrite all
physics, menus, content formats, and networking without a baseline.

