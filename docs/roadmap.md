# Roadmap — from unknown Windows binary to a moddable Linux game

These are **gated milestones**, not promises of automatic decompilation.
Advance only with artifacts that a second developer can reproduce. Estimates
below are ranges for one committed developer/agent workflow, not commitments.

**Canonical target:** Asphalt Duell, using the SHA-256-pinned reference build.
Compatibility with the eGames Mini Car Racing edition is not a milestone gate.
See [ADR-0001](decisions/0001-asphalt-duell-reference.md).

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
[structured-resource consumer map](../analysis/evidence/mcr-02-structured-resource-map.md)
and [record-chain specification](../formats/asphalt-duell-record-chain.md).
The MCR-03 record lineage and consumer trace is recorded in
[mcr-03-record-lineage.md](../analysis/evidence/mcr-03-record-lineage.md).
The MCR-04 vehicle-model resource mapping, candidate payload layout, and tests
are recorded in
[mcr-04-semantic-resource-reconstruction.md](../analysis/evidence/mcr-04-semantic-resource-reconstruction.md),
[the mode-payload specification](../formats/asphalt-duell-mesh-payload.md),
and [the model/variant map](../formats/asphalt-duell-vehicle-resource-map.md).
The variable-step record-chain structure is reproducible, but its semantic
role is unresolved. Initialization, selected-ID population, reset,
construction, and bulk-update writers for the MCR-03 108-byte records are
identified, but their DAT origin remains unresolved. MCR-04 ties IDs 253–356
to an 8-by-13 per-driver vehicle-model lookup and its structured-payload
loader. Individual vehicle names, exact runtime selection, and track-resource
identity remain unknown. M1 remains open until track data and required
textures/audio are identified and inspected.

## MCR-05 — Native vehicle rendering and catalog viewer (active)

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
[ADR-0002](decisions/0002-native-vehicle-renderer.md), the
[viewer guide](mcr-05-native-vehicle-viewer.md), and the
[MCR-05 evidence note](../analysis/evidence/mcr-05-native-vehicle-renderer.md).

MCR-05 PR #7 merged into `main` on 2026-11-01. Its diagnostic vehicle viewer
is the baseline for MCR-06. MCR-06 has traced selector binding, indexed texture
sampling, projected face geometry, and native face-normal/intensity arithmetic.
Picker lighting inputs, live wheel-angle values, exact quad rasterization,
and matched visual parity remain open.

## MCR-06 — Original vehicle appearance reconstruction (active)

- [x] Start from clean `main` after MCR-05 PR #7; create the MCR-06 feature
      branch and verify the pinned local EXE/DAT hashes.
- [x] Add palette-index bounds validation and an explicit per-stage
      `--validate-all` schema for the 104 model/variant combinations.
- [x] Trace face selectors, paired corner fields, palette conversion, and the
      original projected-face, DirectDraw surface Lock/Unlock and Flip path in
      the pinned executable. Implement the signed-selector descriptor lookup
      and UV path. The picker mode-2 path uses a separate supersample buffer
      and resolve; the main view's mode-0 path binds the per-view locked pointer
      and pitch directly to the projected scanline writer. The normal vehicle
      renderer starts at mode 0, but `FUN_0041ed10` copies its configured value
      from a global and can switch zero to mode 1 when game state
      `+0x16d8 == 1`. The captured live state and option value remain unknown,
      so the mode used by the normal vehicle pass is still unobserved.
- [x] Reconstruct mask-width pixel conversion and record RGB565 masks observed
      on the primary surface in the isolated 640×480×16 Wine run. The viewer
      applies those masks. Other display modes and the full picker-light path
      remain unverified; the picker-specific draw path and initial projection
      values are now traced.
- [x] Implement and test both `FUN_00414d00` masked-average branches as
      graphics-free RGB565 helpers: renderer mode 1 uses one packed
      two-sample word per target pixel; picker mode 2 uses the four-sample
      2×2 resolve. The optional integer scanline preview now routes its
      supersampled pixels through the observed RGB565 mode-2 resolver before
      OpenGL upload. Picker mode also ports the hash-pinned 8.8 coefficient
      products, 16.16 vertex transform, rounded origin, signed rows and mode-2
      parity; native viewport clipping and row masks remain open.
- [x] Add a per-face indexed-texture preview with signed UV scales, traced
      selector binding, nearest indexed sampling, and the 32-level palette
      ramp while retaining wireframe, atlas, grayscale, and raw-palette modes.
- [x] Keep all 13 authentic DAT variants selectable by numeric catalog index;
      do not assign shared skin names without visual evidence.
- [x] Trace embedded meshes and the post-texture per-face group byte through
      selector-based component extraction, activation, queueing, and the
      projected-face draw path. The mode-1 loader separately generates four
      wheel groups (64 vertices and 52 faces) and marks them for the projected
      transform path; this is direct wheel geometry evidence, not a binding to
      the separate type-3 component handle. Four animated contact points are
      also traced independently.
- [x] Render the mode-1 generated four-wheel geometry using header radii,
      width, axle offsets, track, and alternating lateral reflection. The V
      toggle preserves the body wireframe, texture atlas, grayscale-index,
      and raw-palette diagnostics. Trace the extra cap selector and 64×16 UV
      corners into the executable-owned indexed descriptor, then bind its
      pinned palette and samples in the renderer. The viewer's U/O and I/K
      controls step the traced angle bytes through the native steering/spin
      matrix as a diagnostic. The byte writers, type-0 queue consumers, and
      front-pair/all-wheel group mapping are traced; live values and matched
      nonzero-angle projection remain unverified.
- [x] Compare isolated picker thumbnails for all eight labels against their
      model rows in one isolated row cycle (`20261102T135021Z-1083342`), and
      compare each original thumbnail with all 13 DAT variants. The pinned
      `row + 0xb0` label table maps the eight visible labels to rows 0–7. Color
      ranking puts variant 8 first in 30/32 row/threshold comparisons; this
      supports it as a candidate but does not read the live selected variant
      in that row cycle.
      The preview setup's preload index flows through `this + 0x16c8`/
      `this + 0x16cc` into the 108-byte model table and DAT lookup. The live
      displayed row is separately observed at child `+0x1820`. A later probe
      reads the selected renderer's texture descriptors and matches every
      indexed buffer to variant 8 for rows 0–7 in a later isolated cycle. Projection, lighting, scale,
      race visibility, and final pixel parity remain open.
- [x] Add a path-filtered, buffer-free DAT read trace to the isolated Wine
      runner and summarize its results against the pinned DAT catalog. In the
      same eight-row picker cycle, one complete variant-8 resource read was
      observed for each model row with no failed reads. Their first-read order
      is consecutive (ordinals 42–49), same-process, and matches the pinned
      preview child's 0–7 row-update loop and `+0x10` selector lookup. This
      supports variant 8 being preloaded for each row update. A later focused
      memory sample reads live displayed rows `0, 1, 2, 2` at child `+0x1820`
      and integer angles at `+0x1824`; the selected renderer's face-table
      pointer is observed. A later focused probe follows the selected
      renderer's descriptor table and matches all texture buffers to variant 8
      for Micro / DAT 274, Kleinwagen / DAT 287, and Straßenkreuzer / DAT 261.
      Each picker renderer has mask `0x6`; all 240 readable row-run records
      have flags zero, so none are suppressed in those picker frames. Two isolated
      race-entry runs
      fully reread DAT 287 (Kleinwagen row 1, variant 8) and show the same
      yellow vehicle at race start. The initial green/hillside course run
      fully loads visibility candidate DAT 0; advancing the course selector
      once to the desert preview changes the only loaded candidate to DAT 1.
      This supports a course-dependent visibility-resource load. A later
      race-memory probe reads the live row-2 renderer's seven variant-8
      materials, row-pointer array, parallel run-count array, and mask `0x6`.
      Stable initial/desert/two-arrow samples contain 122/90/121 runs with
      flags 0/1 and no suppressed runs; a later DAT 2 repeat at 11.14s retains
      121 runs and the same flags. Different clocks and projected positions
      make these course-correlated observations, not causal comparisons. The
      DAT-to-view-map pointer and selector pair remain unobserved. An earlier
      two-arrow sample has 36
      invalid rows and a transient mask `0x7`, so it is excluded. The earlier
      picker-only cycle read none of IDs 0–39 or 41–50, which does not prove
      picker visibility is skipped.
      A focused `Straßenkreuzer` run then showed DAT 261 reread 0.113 seconds
      after final track confirmation, while DAT 287 was read once and the
      initial-course candidate stayed DAT 0. Against that capture, variant 8
      scores 0.779269 at captured viewer scale versus 0.293905 for variant 0.
      A local picker-silhouette fit raises variant 8 from 0.766535 to 0.805068
      at yaw 120°, scale 1.005, and +5 px horizontal shift. This is a measured
      single-image diagnostic; the submitted DAT pointer and native projection
      parameters remain unobserved.
      A fourth race-entry run holds `Straßenkreuzer` / DAT 261 constant, then
      advances the course once: the only fully read visibility candidate
      changes from DAT 0 to DAT 1. Together with the two Kleinwagen cases, this
      is a two-vehicle/two-course resource-load comparison. The later live
      row-array samples change with course choice, but do not directly link
      either DAT payload to the shared visibility-map builder. A later stable
      two-arrow run fully reads DAT 2 and reports 121 valid row runs at 9.52s;
      the transient 6.38s sample is excluded for invalid row records.
      A three-frame picker sample was repeated with seven one-second captures
      after its backdrop disappeared at 87/90 seconds. The repeat keeps the
      backdrop visible and ranks shared yaws at 60°, 80°, 100°, 130°, 150°,
      170°, and 200°; the mismatch means no fixed rotation rate is claimed.
      Variant 8's mean captured-scale IoU is 0.800952 versus 0.263826 for
      variant 0, while shape-only means are 0.808433 / 0.831808. Culling-on
      improves normalized IoU in six of seven frames and scale IoU in all
      seven for this row-2 sample. Keep the global culling-off baseline because
      this does not reproduce the game's row-run mask. The per-resource viewer
      mask stage remains `NOT_APPLIED`.
- [x] Render all 104 resources with textured faces, generated wheel geometry,
      and the embedded wheel-cap material; refresh the schema-9 stage matrix
      from fresh v26 captures with the native fixed-point picker vertex stage,
      integer scanline preview, and mode-2 RGB565 resolve. The 104 captures are
      byte-identical to v25. The updated matrix includes eight row labels,
      ordered rowwise variant-8 reads, per-row color candidates, focused 2°
      yaw scores, culling-off/on comparison, and a shared scale/translation fit
      against the picker thumbnails. The all-13-variant comparison sheet and
      focused-yaw overlay were uploaded to Draft PR #8 with `gh --attach`; the
      hosted links were verified. See the [full 104-row stage
      matrix](../analysis/evidence/mcr-06-stage-matrix.md). Wheel geometry,
      cap UVs, and cap material pass; every original-image row stays
      `NOT_COMPARED`, and the per-resource viewer visibility stage stays
      `NOT_APPLIED`.
- [x] Keep public synthetic CI separate from protected canonical-asset
      validation. Updated `main` intentionally skips CI for Draft PRs; its
      public `linux` check is `SKIPPED`, as expected. The protected workflow is
      on this feature branch, while `main` has only the asset-free workflow.
      GitHub reports no self-hosted runner, protected environment, or branch
      protection, so there is no remote protected result.
- [x] Maintain the MCR-06 Draft PR and publish the v26 104-vehicle catalog,
      four-vehicle review, eight-row candidate sheet, all-row variant review,
      Kleinwagen angle sheet, shared picker-fit overlay, focused 2° yaw overlay,
      and the paired course-selection/race captures correlated with DAT 287 and
      visibility candidates DAT 0/1/2. The latest update adds the selected
      Straßenkreuzer picker/race frames, its desert-course preview/race frames,
      the single-image projection-fit overlay, and the seven-frame picker
      sequence through `gh --attach`; the focused row-2 runtime-pose overlay
      was attached with `gh --attach`, and its hosted URL was verified. The
      all-row runtime material review, focused rows 3–5 projection overlay,
      all-row projection overlay, and three-course context sheet are attached
      through `gh --attach`; the PR body contains 25 hosted media links and no
      local image links. The Draft state is preserved.
      Keep it Draft while matching picker projection, lighting, quad
      rasterization, and textured pixels; linking course DAT 0/1/2 to the live
      row-run builder; and observing flags that overlap mask `0x6`. Material
      selection is now byte-matched for all eight picker rows. The current
      `linux` status is
      `SKIPPED` by the main-branch Draft-PR condition, not a pass; protected
      remote validation remains unavailable.

Current investigation and validation are recorded in the
[MCR-06 appearance evidence note](../analysis/evidence/mcr-06-vehicle-appearance.md).
Protected runner setup is documented in the
[MCR-06 validation guide](mcr-06-appearance-validation.md). The latest local
schema-9 report from run v26 records 104/104 passes for geometry, texture
decode, pixel-format conversion, UV addressing, material binding, texture
application, component-group metadata, generated wheel geometry, cap UVs,
embedded cap material, GPU draw, visible geometry, and integer scanline
rendering. Each resource has four wheel groups, 64 generated vertices, and 52
generated faces. In native picker mode, the integer preview follows the
observed 8.8 matrix, wrapped 16.16 vertex products, rounded geometry origin,
signed-short rows and 2× parity before fitting those coordinates to the
viewer viewport. It does not apply native viewport offsets/clipping, scene row
masks, or write into the locked DirectDraw surface. A viewer pose diagnostic
applies the traced steering/spin order, but live angle values and native
      nonzero-angle 8.8 projection remain unverified. One isolated picker cycle
      captures all eight labels and reads all eight variant-8 DAT resources in
      consecutive row order, matching the pinned preload loop and selector
      lookup. A later all-row process-memory cycle reads the displayed row and
      integer angle for each capture and matches every selected indexed texture
      buffer to that model's variant 8. Variant 8 leads 30/32 color metrics.
Focused 2° yaw windows around each prior 10° candidate raise same-model
silhouette scores from 0.769395 to 0.775730 with culling off and from 0.775150
to 0.785714 on. At viewer-captured pixel scale, center-aligned scores rise
from 0.767115 to 0.774340 off and from 0.770136 to 0.783577 on. The shared
scale-1.0050 and (-2,+0)-pixel fit scores 0.726777 against 0.711344 with no
added transform within those focused candidate windows. This is an empirical
local fit, not a recovered native projection. The isolated RGB565 mode is one
observed Wine configuration. Original-image comparison remains
`NOT_COMPARED` for all 104 resources because viewport placement, row masks,
lighting and final pixel placement are unmatched. These pipeline passes do not
establish appearance parity.

### Remaining MCR-06 review gates

The eight-row picker cycle visually confirms each displayed label, reads the
live selected row and angle, and directly matches every sampled live texture
buffer to variant 8 for that row. A later memory pass byte-matches the
variant-8 source face-selector and component-group sequences against the live
renderer prefixes for all eight rows; live face counts equal source faces plus
52 and pointer spacing yields a 52-byte face-record stride. It does not compare
vertices, corner indices, UVs, colors, or generated-face contents. Bounded
variant-8 silhouette fits improve IoU on all eight original captures. Two
Multi captures repeat an empirical live-angle to best-silhouette yaw offset of
−28° and improve pixel-scale silhouette IoU, but screenshot and memory samples
are not frame-locked and do not establish a native angle conversion. Matched
projection, lighting, and textured-pixel comparisons remain open.

The active race renderer's two row arrays and mask are observed in six stable
samples: four row-2 samples match DAT 261 / variant 8, and two Micro / row-0
samples match DAT 274 / variant 8. DAT 0 is fully read in both an 8.00s row-2
sample and an 8.62s Micro sample; their tables contain 122 runs across 36 rows
and 46 runs across 30 rows, respectively. Both use mask `0x6` and suppress no
runs. The close but different clocks and different geometry do not isolate a
vehicle-only cause. The DAT 0/1/2 row-run tables and the later DAT 2 repeat
remain course-correlated observations. A run whose flags overlap mask `0x6`
remains to be found. The Kleinwagen and
Straßenkreuzer course pairs each keep their vehicle DAT constant while one
course-selector step changes the only fully read candidate from DAT 0 to DAT 1.
The two-arrow selection fully reads DAT 2. Together with the initial-course
comparison across DAT 287 and DAT 261, this supports course/resource selection
independently of the two tested vehicle resources. Live race samples read mask
`0x6` and course-correlated row tables, but the DAT input pointer and a
mask-suppressed run remain unobserved.

The additional two row-0 Micro race samples match their eight live texture
buffers to variant 8. They read valid 30-row tables with 46 and 45 runs on
DAT 0 and DAT 2, respectively, under mask `0x6`, with zero suppressed runs.
The owner manually confirmed under Wine that Arrow Up accelerates the car
forward after the race has started. An isolated automation retry waited for
green start lamps followed by two dark frames, then held Up for ten seconds;
sampled car-ROI pixels still did not change. The XTEST helper verified focus
and sent key events to the private X11 window, but game-side receipt is not
proven. Treat the control mapping as user-confirmed and the automated input
path as unresolved; repeating that same key injection without changing the
delivery method is unlikely to add evidence.

An isolated picker cycle warms its 100-Hz angle poll before the scored Micro
frame. The screenshot-nearest sample is within 3.294 ms for Micro and within
4.156 ms for rows 1–7. The selected row, variant-8 material buffers, and source
face selector/group prefixes match for all eight displayed rows. Against
those near-time angles, the empirical viewer-only −16° offset improves
normalized silhouette IoU on all eight rows; the mean rises from 0.6719 to
0.7546. This is a measurable picker-pose improvement, not native camera math
or textured-pixel parity. The 104-resource batch remains at its zero-offset
default. Next compare textured pixels and projection against matched original
frames, and investigate the race-start input path with a different delivery
method before another movement comparison. The earlier desert-selection
attempt stayed at the main menu and contributes no renderer evidence.
The repeatable seven-frame picker series strengthens variant-8 scale matching
and gives a pose-matched culling-on improvement for one vehicle. Live material
samples for rows 0–7 match their row's variant 8 across every texture, and all
eight picker row-run tables suppress zero rows under mask `0x6`. Separate race
samples observe the live mask and row arrays, but do not yet show a run
suppressed by that mask or link DAT 0/1/2 bytes to the view map. The first run's
missing backdrop is not reproduced and remains unexplained. Keep PR #8 Draft until matched textured-pixel comparisons, native projection
and rasterization parity, and a course-linked run with mask-overlapping flags
are evidenced.

- [x] Trace and render the mode-1 wheel geometry and its static placement.
      `FUN_00415d20` and `FUN_00415ec0` generate the wheel vertices/faces;
      `FUN_00413a60` reads each wheel marker and calls `FUN_00416470` for its
      transform. The separate queued ID at `+0x23240`, detached type-3
      component handle, and four rolling contact points still have no proven
      relation to this generated mesh. The cap selector, corners, and
      executable-owned indexed material are now traced and rendered. Dynamic
      steering/spin remain open.
- [x] Trace the separate queued object list through its pixel consumer.
      `FUN_00421170` records pass through `FUN_00423a20` and
      `FUN_00423c50`'s type-1 indexed-bitmap path; projected vehicle faces use
      the distinct type-0 path. The separate type-3 queue is populated by
      scene records in `FUN_00411e10`, projected by `FUN_00423a20`, and drawn
      through the line overlay at `FUN_00437660`/`FUN_004379a0`. This is a
      third, line-based pixel path. No evidence links those records to the
      detached type-3 component handle or the generated wheel groups. The
      selected runtime mesh index remains unresolved.
- [x] Capture the selected DirectDraw mode and returned surface format. The
      isolated trace records `SetDisplayMode(640, 480, 16)` and a locked
      640×480 backbuffer with pitch 1280 and RGB565 masks; the primary-surface
      creation reports the same format. Wine enumerates 32-bit and 8-bit
      modes, but the pinned game selects 16 bpp in this run.
- [ ] Read the normal vehicle pass's live renderer mode and complete the
      picker projection/light and vehicle-transform match. The 2026-11-02
      isolated race-start capture confirms a live gameplay vehicle, but the
      renderer's game-state branch and global option were not read from process
      state. The picker draw path, initial angle, and projection parameters are
      traced; face-normal/intensity arithmetic is traced.
- [ ] Match the original picker DAT resource, screen-space projection, and
      visibility state for pixel comparison. Direct material-buffer matches
      confirm variant 8 for all eight displayed picker rows; complete
      geometry-to-DAT identity remains open. The eight scheduled row/angle
      samples and pose-centered scores quantify model selection and silhouette
      deltas, while the bounded screen fits remain diagnostic. They do not
      match textured pixels, native projection, lighting, or rasterization. The face renderer's per-face
      orientation check and race mask `0x6` are observed; the course DAT
      selector pair and DAT-to-view-map input remain unknown. See the
      [stage matrix](../analysis/evidence/mcr-06-stage-matrix.md). Every
      original-image matrix row stays `NOT_COMPARED` and every course
      per-resource viewer visibility stage stays `NOT_APPLIED`.
- [x] Implement the traced `FUN_004142e0` edge/span and packed-UV path in an
      optional CPU preview, with graphics-free regression vectors and a
      104-resource render pass. The preview uses the viewer projection and
      omits native row-run filtering.
- [x] Trace `FUN_0044c0c0`'s visibility-grid-to-row-run expansion and port it
      as a bounded graphics-free helper with synthetic regression vectors.
      Static run-code meanings are resolved and all 50 selector-table resource
      grids are decoded by a bounded hash-pinned audit. The live race row
      arrays and view mask are observed, but the selected DAT map pointer and
      DAT-to-builder input remain unlinked, so the helper is not connected to
      the 104-resource viewer matrix. See the
      [visibility payload spec](../formats/asphalt-duell-visibility-map.md)
      and [metadata audit](../analysis/evidence/mcr06-visibility-resource-audit.json).
- [ ] Compare that preview's coverage and UV samples against matched original
      pixels after matching the native camera, runtime variant, and row-run
      state.
- [ ] Provision the protected workflow's main-branch runner/environment and
      record a remote protected result when that gate can be run without
      changing the Draft review boundary.

MCR-05 does not complete M2: the vehicle viewer has no track, race loop,
physics, audio, or compatibility claim. Continue the full native game vertical
slice under M2 after the vehicle-rendering milestone is reviewed.

## M2 — Native vertical slice (weeks)

- [ ] Establish an isolated Asphalt Duell runtime reference for graphics,
      timing and controls. The original MCR-03 bounded Wine replay, with `Y:`
      registered as a CD-ROM, opened and read `datfile.dat` but did not capture
      the introduction. The later PR #5 headless replay used isolated Xvfb,
      initialized DirectDraw at 640×480×16, read `datfile.dat`, and captured
      the introductory trailer from the virtual display; see
      [the runtime evidence](../analysis/evidence/mcr-03-headless-wine.md).
      A controlled follow-up sent one Return at 15 seconds and captured the
      driver setup panel/dialog at 20 seconds. The maintainer identifies this
      post-trailer destination as the main menu. A later bounded input sequence
      reached track selection and captured the Kleinwagen at a race start in
      `analysis/raw/runtime-traces/mcr03/followup/20261102T063859Z-1002774/`.
      The race-start screenshot does not read live renderer or visibility
      state; controls, audio, timing, and full graphical compatibility remain
      unverified, so behavioral fidelity is not yet established.
- [x] Add SDL3 window, event, keyboard, and mouse handling for the MCR-05
      vehicle viewer. Game timing and audio services remain open.
- [x] Select OpenGL 3.3 Core for the MCR-05 viewer in ADR-0002; full native
      frame-render parity remains unverified.
- [x] Add viewer camera/projection and direct DAT vehicle display. Game scene
      reconstruction and track rendering remain open.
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
- [ ] Clear instructions for supplying one's own original assets locally.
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

