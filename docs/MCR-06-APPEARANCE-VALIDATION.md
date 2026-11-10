---
title: "MCR-06 Appearance Validation Guide and History"
summary: "Asset-validation commands, isolated-runtime safety constraints, protected-CI limits and the dated validation history of MCR-06. Use for reproduction; current state is in docs/HANDOFF.md."
category: guide
status: historical
tags:
  - validation
  - mcr-06
  - runtime
  - reproduction
---

# MCR-06 appearance validation

## Current handoff

For the milestone result, verified behavior, stage-status meaning, and deferred
work, start with the [MCR-06 handoff](MCR-06-HANDOFF.md). This guide retains
the detailed local commands and protected-CI setup requirements. Historical
run notes below describe what was known at each capture date; the handoff and
the opening summaries of the evidence report and stage matrix give the current
disposition.

> **Status note (after merge):** PR #8 was merged to `main` as squash commit
> `a9e11c525bfd331157e83cf1b081a2d03940f5d2` on 2026-11-03. Dated sections below
> that say PR #8 "remains Draft", that its `linux` check is skipped, or that the
> protected workflow is absent from `main` describe the state on their own
> capture dates, before the merge. They are kept unchanged as history. The current
> disposition is in the [MCR-06 handoff](MCR-06-HANDOFF.md#review-and-merge-state).

## Public CI

The existing public `ci.yml` remains asset-free. It builds the native viewer
and graphics-free core, runs synthetic decoder/material tests, and performs a
synthetic OpenGL smoke draw. It installs `python3-pil` for the headless input
helper's bounded-argument safety tests and verifies the import before CTest.
Optional local-asset CTest cases return skip code 77 when the canonical DAT is
absent. No public workflow downloads the game or receives asset credentials.

## Protected canonical-asset workflow

`.github/workflows/mcr06-protected-assets.yml` is manually dispatched and
runs only when the selected ref is `main`. The workflow has been on `main`
since PR #8 was merged as `a9e11c5`. Before a remote protected run can use the
canonical assets, the maintainer must still configure branch protection and a
GitHub environment named `original-asset-validation` with required reviewers,
and register a dedicated self-hosted Linux runner carrying labels `linux` and
`mcr-private-assets`.

Mount the canonical files read-only outside the runner checkout at:

```text
/srv/mcr-private-assets/AsphaltDuell.exe
/srv/mcr-private-assets/datfile.dat
```

The runner needs the project build dependencies, SDL3, OpenGL/Mesa, Xvfb,
Python 3, CMake, and Ninja. The job checks both canonical hashes and verifies
that the files are not writable before configuring `MCR_DAT_ASSET` and
`MCR_EXE_ASSET` to the external DAT and EXE paths. It runs the normal dev CTest
suite, including the 104-resource integer scanline preview and OpenGL frame
upload. The report is held in a temporary directory,
only per-stage counts are printed, and no proprietary artifact is uploaded.
There are no asset credentials in the job.

The workflow has not been exercised on GitHub: `gh run list --workflow
mcr06-protected-assets.yml` returned no runs when checked on 2026-11-03. The
workflow file is on `main`, and GitHub lists it as `active`. Checked read-only
on 2026-11-03, GitHub reports zero environments, zero self-hosted runners, and
no branch protection or rulesets for `main`. The public `ci.yml` skips Draft
PRs. PR #8 was Draft during review, so its public `linux` check was `SKIPPED`
by design; that was expected Draft behavior, not a failure or a validation
result. Configure the environment, runner, read-only mounts, and branch
protection before treating a remote protected job as available. No skipped or
absent check is a 104-resource pass.

## Local canonical-asset run

With the canonical DAT and EXE at their ignored default paths:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure -R mcr06-canonical-appearance-validation
```

The test checks the pinned DAT and EXE hashes, runs
`mcr_vehicle_viewer --validate-all --native-picker-camera
--integer-scanline-preview` under Xvfb and software OpenGL, parses schema
version 9, and checks the exact 8 × 13 model/variant matrix plus each
stage field. It also requires four generated wheel groups, 64 vertices, and 52
faces per resource, and verifies the executable-owned cap texture, its UVs,
and material binding. The report is bound to the pinned executable hash and
RGB565 masks captured in the isolated Wine run.
Geometry, texture decode, pixel conversion, UV addressing, material binding,
texture application, component-group metadata, wheel geometry, cap UVs, cap
material, GPU draw, visible geometry, and integer scanline render pass for all
104 resources in the
local canonical run. These are viewer pipeline stages, not appearance-
compatibility passes. The signed selector, texture-descriptor binding,
projected corners, UV inputs, and native face-normal/intensity arithmetic are
traced through the projected-face and scanline consumers. The picker selector
now traces from label IDs through the selected preview object to that same
projected-face renderer. Its mode-2 path renders into a separate supersample
buffer and calls `FUN_00414d00` to resolve into the locked DirectDraw target;
the trace does not show a direct alias. That function selects its one-axis
packed-pair branch when renderer field `+0x174` is 1 and its 2×2 branch for
the picker's mode 2. Core RGB565 helpers test both arithmetic paths, including
destination-underlay handling. The optional integer scanline preview now
uses the RGB565 pack/unpack helpers and the mode-2 resolver before uploading
its frame to OpenGL; the mode-1 helper remains a graphics-free tested path.
The isolated Wine trace separately records the game selecting 640×480×16 and
the locked backbuffer returning RGB565 masks; the normal vehicle renderer's
live `+0x174` mode remains unobserved. The setup/preload path also reads the
mapper's variant argument through the state pointer at `this + 0x16c8` and
preload index at `this + 0x16cc`; later process-memory samples observe the
displayed row separately at embedded child `+0x1820`. A later probe follows
the selected renderer's texture descriptors and matches all sampled material
buffers to variant 8 for picker rows 0–2; the full geometry allocation has not
been matched to its source mesh. A separate
profile/config setup stores
variant 8 when an active model descriptor's copied byte at `+0x81` is `-1`;
pointer identity with the table used by this picker has not been established.
Its initial angle and projection block are also recovered; exact lighting,
full projection matching, and native-equivalent edge/span output remain open.
The main
view's mode-0 path is joined from the per-view DirectDraw lock to the projected
scanline writer: the frame supplies the locked pointer and half-pitch to the
scene queue, which binds the pointer at renderer `+0x14c` and uses that pitch
for scanline rows. The normal vehicle pass's configured mode is still
unobserved at runtime. Its renderer starts with mode 0; the shared view setup
copies the first word from the view-mode global and can change zero to mode 1
when game state `+0x16d8` equals 1. The captured state and option value are not
read. The mode-1 loader independently generates four wheel groups per
resource: 64 vertices and 52 faces. `FUN_00413a60` reads each per-vertex group
marker and calls `FUN_00416470` for its static transform. The viewer uses these
generated vertices, header-derived radii, width, axle offsets, and alternating
lateral reflection. The cap selector and 64×16 corner UVs are traced through
`FUN_00415ec0` to the indexed descriptor initialized by `FUN_00416620`. The
descriptor maps to file offset 397432 in the pinned EXE; its 16-entry palette
and 1024 indexed samples are read only from that hash-matched executable and
bound as a separate material layer. The interactive viewer now provides U/O
steering and I/K spin pose steps using the observed matrix order and the
`0.024543691`-radian byte increment. Static tracing now maps `+0x284` to
steering on wheel group markers 1–2 and `+0x288` to spin on all four groups.
The diagnostic derives each pose from the zero-angle assembly; it does not read
live values from the normal vehicle pass or establish nonzero-angle pixel
parity.
Graphics-free regressions check the zero baseline, spin sign,
reflection/steering order, and rear-wheel steering exclusion. The native
renderer smoke test also draws a nonzero pose through both GPU and
integer-scanline paths. The 104-row catalog remains rendered at zero angles.
Static tracing reaches the native object queue: `FUN_0041fce0` reads an ID
from `this + 0x23240`, `FUN_00421170` stores pointers from `this + 0x7cd4`,
and `FUN_00424540` resolves the ID to an object. `FUN_00423a20` tags these
entries as queue type 1; `FUN_00423c50` routes type 1 through the clipped
16-bit raster functions `FUN_00401050`/`FUN_00401120`. Before dispatch,
`FUN_00423a20` calls `FUN_00423910`, which reads the point pointer stored at
`+0x7cd4`, transforms it, and stores projected x/y/depth in the queue entry.
The final type-1 bitmap branch consumes these projected coordinates; it does
not resolve the pointer to a wheel mesh. Separately, the type-3 cylinder is base
handle 5 and appears three times in component data; active detached parts use
the type-0 projected-face path, but no evidence identifies those components
as wheels or places them at the four contact points. Complete direct-offset
searches confine the component-list fields to construction, activation,
detached queueing, and reset functions; computed or aliased accesses remain
outside that search.

The angle trace now distinguishes the two type-0 queues. `FUN_00423a20` tags
category-0 records as type 0 and category-1 records as type 1. `FUN_00423c50`
loads `+0x1e/+0x1f` and fills object fields `+0x284/+0x288` in the type-0
branches of both `+0x1ac0c` and sorted `+0x1ac04`; type-1 records use the
clipped raster path and skip those angle loads. The earlier `+0x7b8` candidate
is a category-1 branch/index path through `FUN_00407850`/`FUN_00407a70`, not a
wheel-angle source.

Two producers reach the wheel fields. `FUN_0040b9c0`, called from
`FUN_00420e80`, converts vehicle-state floats at `+0x778/+0x790` into the
sorted type-0 record's angle bytes. `FUN_0040e6c0` conditionally copies bytes
from 16-byte samples at `+0x413f0` into the unflagged type-0 record; the sample
stream's producer is still unresolved. The per-vehicle `FUN_00408590` motion
update writes the `+0x778` input from control/motion state and advances `+0x790`
from motion projected onto the vehicle direction, matching their front-steer
and all-wheel-spin consumers. That formula-to-role mapping is an inference;
the live numeric values remain unobserved. `FUN_00413a60` passes each wheel
marker to `FUN_00416470`; that consumer applies `+0x284` to markers 1–2 and
`+0x288` to all four markers. The viewer's U/O and I/K controls step these
native byte inputs, but they remain diagnostics and do not read live game
state. Full evidence IDs, exact instructions, and hash references are in the
[wheel-angle producer and consumer trace](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md#2026-11-02-follow-up-resolve-wheel-angle-producers-and-mesh-consumer).

Reference comparison remains `not_compared` for every resource because the
captures are not matched in camera and scale. See the [full 104-row stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md) for per-resource payload
counts and pipeline results.

## Wheel pose diagnostic capture

`analysis/scripts/capture_mcr06_wheel_pose_diagnostic.py` captures the selected
viewer model and variant at zero wheel pose and at a requested steering/spin
byte pair. It uses XTest input only inside an explicitly marked Xvfb session,
captures the viewer window, and writes an annotated comparison plus the two
source screenshots and a viewer log under ignored `analysis/raw/`. Python
Xlib, Pillow, ImageMagick `magick import`, Xvfb with XTest, and the built viewer
are required. This is Linux viewer evidence, not a capture of the original
game or evidence of live angle values.

The comparison attached to PR #8 (Draft during review; merged as `a9e11c5`) is
reproducible with:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY \
  xvfb-run -a -s '-screen 0 1024x768x24 +extension GLX +render -noreset' \
  env MCR_CAPTURE_ISOLATED_XVFB=1 SDL_VIDEODRIVER=x11 \
    LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  python3 analysis/scripts/capture_mcr06_wheel_pose_diagnostic.py \
    --viewer build/dev/mcr_vehicle_viewer \
    --dat extracted/asphalt-duell/datfile.dat \
    --exe original/asphalt-duell/AsphaltDuell.exe \
    --model 0 --variant 0 --steering-steps 20 --spin-steps 32 \
    --output analysis/raw/mcr06-pr-evidence/wheel-pose-diagnostic.png
```

The `--exe` input is read by the viewer for its embedded cap material; the
original executable is not launched. The documented command clears inherited
display variables before `xvfb-run` and sets the explicit marker inside the
Xvfb process; the helper fails when the marker is absent. GitHub CLI 2.99.0 or
newer uploaded the annotated image with `gh pr edit --attach`. The published
body was re-read and verified to contain the GitHub-hosted attachment URL and
no local media path.

## Isolated picker DAT read summary

The bounded run `20261102T115002Z-1066106` passed the private-Xvfb smoke check,
used the default headless display, and verified the mounted and repository EXE
and DAT hashes after its expected 58-second timeout. Its 55-second picker
capture shows `Kleinwagen`. A path-filtered trace records one complete read of
each of the eight model rows' variant-8 resources. Those are batch reads during
picker initialization; they do not identify which loaded DAT resource the
selected car rendered from. The selected runtime variant and matched pixel
parity remain unresolved.

To regenerate the sanitized summary from the ignored trace and tracked catalog:

```sh
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir analysis/raw/runtime-traces/mcr03/followup/20261102T115002Z-1066106 \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-label Kleinwagen \
  --output analysis/raw/runtime-traces/mcr03/followup/20261102T115002Z-1066106/dat-read-summary.json
```

`--picker-label` records the visible label reviewed in `picker-55s.png`; the
syscall parser does not infer UI state. The runner uses `-s 0` and restricts
the trace to the read-only DAT path; neither
the syscall log nor summary contains asset bytes. The tracked matrix includes
the eight observed resource IDs, offsets, and complete-read counts in a
separate section. This does not change any of its 104 `NOT_COMPARED` reference
statuses.

The latest direct canonical render produced schema-9 report
`analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json`
and 104 ignored PPM captures under
`analysis/raw/mcr06-native-all-variants-v26-angle-trace`. V26 applies the recovered 8.8/16.16 picker
transform and `FUN_004156c0` mode-2 viewport placement/clipping before the
integer scanline pass and RGB565 resolve. The catalog preview chooses centered
viewer offsets; it does not claim the game's runtime picker offsets. Geometry,
texture decode, pixel conversion, UV addressing, material binding, texture
application, component-group metadata, generated wheel geometry, cap UV and
material, GPU draw, visible geometry, integer scanline, and native viewport
clipping pass for all 104 resources, with 104 visible and zero failures. The
fresh v26 PPM captures are byte-identical to v25. Static tracing now resolves
the angle-byte writers, queue filters, and wheel-group transform; runtime angle
values, picker placement, row masks, lighting, DAT selection, animated poses,
and pixel parity against a matched original capture remain unresolved. Therefore
`reference_comparison_status` remains `not_compared` for every row.

To reproduce the current matrix, all-vehicle catalog, and picker comparisons,
first run the canonical batch. Generate the color and angle reports below
before rendering the tracked matrix.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY \
  SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 \
  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  timeout --signal=TERM --kill-after=3s 180s xvfb-run -a \
  -s '-screen 0 1024x768x24 +extension GLX +render -noreset' \
  ./build/dev/mcr_vehicle_viewer --validate-all --native-picker-camera \
    --integer-scanline-preview \
    --dat extracted/asphalt-duell/datfile.dat \
    --exe original/asphalt-duell/AsphaltDuell.exe \
    --report analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json \
    --capture-all analysis/raw/mcr06-native-all-variants-v26-angle-trace
```

The renderer still applies each face's signed selector, texture descriptor,
masked indexed sample, and 32-level palette value. The current color review
uses v25 captures:
`analysis/raw/mcr06-variant-color-ranking-v11-native-viewport-v25.json` ranks
variant 8 first for all eight isolated picker rows under four histogram
settings. This is a livery candidate only; it does not establish the live DAT
ID, camera, lighting, or pixel parity. Refreshed ignored evidence includes the
104-resource catalog, eight original picker crops against variants 0 and 8,
and all 13 candidates for each of the eight picker rows. Their runtime camera,
row-mask filtering, lighting, and selected variant remain unmatched.

Reproduce the v25 color ranking and five-pose Kleinwagen angle comparison:

```sh
python3 analysis/scripts/compare_mcr06_variant_color_histograms.py \
  --capture '0=analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png' \
  --capture '1=analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png' \
  --capture '2=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --capture '3=analysis/raw/runtime-traces/mcr03/followup/20261102T004930Z-864490/screen.png' \
  --capture '4=analysis/raw/runtime-traces/mcr03/followup/20261102T005122Z-865525/screen.png' \
  --capture '5=analysis/raw/runtime-traces/mcr03/followup/20261102T005311Z-866381/screen.png' \
  --capture '6=analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png' \
  --capture '7=analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png' \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v25-native-viewport \
  --output analysis/raw/mcr06-variant-color-ranking-v11-native-viewport-v25.json
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 0 \
  analysis/raw/mcr06-angle-sweep-model1-v0-native-viewport-v25
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 8 \
  analysis/raw/mcr06-angle-sweep-model1-v8-native-viewport-v25
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-native-viewport-v25 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-native-viewport-v25 \
  --output analysis/raw/mcr06-angle-review-model1-native-viewport-v25.json
python3 analysis/scripts/render_mcr06_picker_angle_review.py \
  --scores analysis/raw/mcr06-angle-review-model1-native-viewport-v25.json \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-native-viewport-v25 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-native-viewport-v25 \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-native-viewport-v25.png
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json \
  --capture-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v25-native-viewport \
  --color-ranking-report analysis/raw/mcr06-variant-color-ranking-v11-native-viewport-v25.json \
  --angle-review-report analysis/raw/mcr06-angle-review-four-representatives-native-viewport-v25.json \
  --culling-diagnostic-report analysis/raw/mcr06-angle-review-four-representatives-culling-v25.json \
  --runtime-dat-read-report analysis/raw/runtime-traces/mcr03/followup/20261102T115002Z-1066106/dat-read-summary.json \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md
python3 analysis/scripts/render_mcr06_vehicle_catalog.py \
  --capture-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --output analysis/raw/mcr06-pr-evidence/vehicle-catalog-104-v26-angle-trace.png
python3 analysis/scripts/render_mcr06_picker_camera_review.py \
  --source-sheet analysis/raw/mcr06-pr-evidence/vehicle-reference-review-wheels-v10.png \
  --capture-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-review-v26-angle-trace.png
```

The comparison sheet is
`analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-native-viewport-v25.png`.
The metric normalizes scale and framing, so it ranks view-angle candidates; it
does not measure native projection, lighting, or pixel parity.

The picker label table and selector path map the four captures to rows 0, 1,
6, and 7; the Meloreas and Hengst labels are corroborated by six and seven
logged right-arrow actions. A separate static fallback is consistent with the
visual livery candidate but does not prove the picker used that table or
selected variant 8. An exploratory hue-histogram rank against all 13 variants
also selects variant 8 for each of the eight captured rows under all four
tested bin/threshold settings. These are color-distribution observations only.

The fresh v22 batch completed with 104 resources visible and zero failures
under Mesa llvmpipe; its RGB565-resolved PPMs differ from v21. Local dev and
graphics-free core tests pass after the row-run helper addition. The generated
matrix records 104/104 passes for the viewer stages, `NOT_APPLIED` visibility
masks, and `NOT_COMPARED` original references. The unmatched native projection,
row-run filtering, light, and runtime variant keep every original comparison
`not_compared`.

## Picker angle candidate review

The isolated run `20261102T044346Z-980451` captured the Kleinwagen turntable at
52–56 seconds. A 37-angle viewer sweep for DAT 279 (variant 0) and DAT 287
(variant 8) was ranked by independently normalized silhouette IoU. Variant 0
scored higher in four of five frames; variant 8 scored higher in one. The
separate color-histogram candidate ranking favors variant 8. Neither result
identifies the live DAT variant or establishes pixel parity. Projection,
physical scale, pixel placement, lighting, depth, and row-run visibility are
not matched; the 104-row matrix stays `NOT_COMPARED`.

The score report and contact sheet are reproducible from the ignored runtime
captures and 37-angle viewer sweeps:

```sh
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-20261102 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-20261102 \
  --output analysis/raw/mcr06-angle-review-v1.json
python3 analysis/scripts/render_mcr06_picker_angle_review.py \
  --scores analysis/raw/mcr06-angle-review-v1.json \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-20261102 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-20261102 \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-angle-review-v1.png
```

## 2026-11-02 follow-up: fresh Kleinwagen capture and selector probe

Private-Xvfb run `20261102T081358Z-1021723` passed the isolation smoke check
and the canonical EXE/DAT hash checks. Its 70-second capture remains in the
Kleinwagen picker. Wine recorded a 640×480×16 DirectDraw surface with RGB565
masks. The screenshot SHA-256 is
`8abfe1c887ee063807f41a30d5a9fc1cc98afe96c59b1c02319d26d9151aef1e`.
Comparing its picker thumbnail against all 13 v21 Kleinwagen renders ranked
DAT 287 / variant 8 first under all four histogram settings. This adds a color
candidate only; it does not resolve the runtime DAT selector or image parity.
The full 104-row matrix therefore stays `NOT_COMPARED` against original images.

Reproduce the single-row candidate report and comparison sheet with:

```sh
python3 analysis/scripts/compare_mcr06_variant_color_histograms.py \
  --allow-subset \
  --capture '1=analysis/raw/runtime-traces/mcr03/followup/20261102T081358Z-1021723/screen.png' \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v21-rowrun \
  --output analysis/raw/mcr06-variant-color-ranking-v6-runtime-probe.json
python3 analysis/scripts/render_mcr06_variant_review.py \
  --capture analysis/raw/runtime-traces/mcr03/followup/20261102T081358Z-1021723/screen.png \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v21-rowrun \
  --model 1 --first-dat-id 279 --label Kleinwagen \
  --output analysis/raw/mcr06-pr-evidence/vehicle-variant-review-runtime-probe-v1.png
```

The comparison is included as a GitHub-hosted image in [Draft PR #8](https://github.com/Nerver-zip/mini-car-racing-decomp/pull/8).

An isolated Wine GDB attach probe (`20261102T082045Z-1024592`) identified the
unnamed picker child by its `0x00400000–0x0047ffff` mapped image range, matching
the pinned EXE's PE image base and size. It attached to WPID `0x000000fc` and
set a breakpoint at `FUN_0044ee10` (RVA `0x4ee10`), but the target exited with
`0xc0000005` before the breakpoint and no selector value was recorded. The
cause of the process exit is undetermined; the GDB log is not runtime selector
evidence. Renderer mode, runtime DAT variant, visibility-map ID, and view mask
remain unknown. The public `linux` check on the Draft PR remains `SKIPPED` by
the updated main-branch policy and is not a validation result.

## 2026-11-02 follow-up: type-3 overlay trace and local test rerun

Ghidra analysis bound to the same pinned EXE resolves the per-view type-3
queue. `FUN_00411e10` (RVA `0x11e10`) creates entries from scene records and
increments the view object's `+0xdee8` count. `FUN_00423a20` projects these
entries; `FUN_00423c50` routes them to `FUN_00437660`/`FUN_00437750`, which
clip and rasterize line segments. `FUN_004379a0` checks the row-run mask and
blends 16-bit channel values into the per-view surface. Evidence is retained
in `analysis/raw/evidence-bundles/mcr06/mcr06-type3-line-overlay-20261102-v1.json`.
This path is separate from projected vehicle faces and the clipped indexed
bitmap path. It does not associate the type-3 records with the detached
component handle or generated wheel groups.

Fresh local validation passed: the development build needed no work and CTest
passed 19/19, including `mcr06-canonical-appearance-validation`; the core build
reconfigured cleanly and CTest passed 17/17. Regenerating the tracked matrix
from the v21 report and captures produced no diff. The attached v21 visuals
remain current, so no duplicate attachment upload was made. On GitHub, the
Draft PR's public `linux` check remains `SKIPPED` as intended by `main`'s Draft
policy. There is still no remote protected result because the protected
workflow is absent from `main` and the repository has no matching runner,
environment, or branch protection.

On fetched `main`, PR #8 remains Draft and its public `linux` check is
`SKIPPED` by the Draft-PR condition. This is expected behavior, not a pass or
failure. GitHub lists only the public CI workflow on `main`; the protected
workflow is present only on the feature branch. GitHub reports no branch
protection, no environment, and zero self-hosted runners, so no remote
protected result is available. See the
[evidence report](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md) and
[roadmap](../docs/ROADMAP.md) for the remaining native and infrastructure gates.

## 2026-11-02 v22 RGB565-resolve follow-up

The latest canonical batch is v22: 104/104 resources visible, zero failures,
and every viewer pipeline stage passes. Its PPMs differ from v21 because the
optional scanline preview now uses the observed RGB565 pack/unpack functions
and the mode-2 2× resolve before OpenGL upload. The tracked stage matrix points
to v22; all 104 original-image rows remain `NOT_COMPARED`, and visibility
masks remain `NOT_APPLIED`.

The RGB565-resolved color ranking report
`analysis/raw/mcr06-variant-color-ranking-v8-rgb565-resolve.json` ranks variant
8 first for all eight captured vehicle rows under four hue-histogram settings.
The six-pose row-2 silhouette review uses 37-angle sweeps for DAT 253 / variant
0 and DAT 261 / variant 8. Mean IoU is 0.7665 and 0.7662, respectively;
variant 0 ranks higher in two poses and variant 8 in four. The score remains
qualitative because the mask includes livery and normalizes scale and framing.
The five-pose Kleinwagen v22 review gives mean IoU 0.7857 for variant 0 and
0.7985 for variant 8, with variant 8 ranking higher in four frames. These
silhouette scores remain qualitative for the same reasons.

The sweep runner captures 37 angles for each candidate. Give every run a new,
nonexistent output directory under ignored `analysis/raw/`:

```sh
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 2 0 \
  analysis/raw/mcr06-angle-sweep-model2-v0-rgb565-resolve-v22
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 2 8 \
  analysis/raw/mcr06-angle-sweep-model2-v8-rgb565-resolve-v22
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-53s.png' \
  --original-image '60s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-60s.png' \
  --original-image '75s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-75s.png' \
  --original-image '90s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-90s.png' \
  --original-image '105s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-105s.png' \
  --original-image '115s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model2-v0-rgb565-resolve-v22 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model2-v8-rgb565-resolve-v22 \
  --output analysis/raw/mcr06-angle-review-model2-rgb565-resolve-v22.json
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 0 \
  analysis/raw/mcr06-angle-sweep-model1-v0-rgb565-resolve-v22
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 8 \
  analysis/raw/mcr06-angle-sweep-model1-v8-rgb565-resolve-v22
```

The v22 five-pose Kleinwagen report and sheet are
`analysis/raw/mcr06-angle-review-model1-rgb565-resolve-v22.json` and
`analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-rgb565-resolve-v22.png`.
The isolated source frames are `screen.png` and `picker-53s.png` through
`picker-56s.png` under
`analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/`.
Recompute the five-pose scores and sheet with:

```sh
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-rgb565-resolve-v22 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-rgb565-resolve-v22 \
  --output analysis/raw/mcr06-angle-review-model1-rgb565-resolve-v22.json
python3 analysis/scripts/render_mcr06_picker_angle_review.py \
  --scores analysis/raw/mcr06-angle-review-model1-rgb565-resolve-v22.json \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-rgb565-resolve-v22 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-rgb565-resolve-v22 \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-rgb565-resolve-v22.png
```

PR #8 remains Draft as requested. `main` now skips public CI for Draft PRs, so
`linux: SKIPPED` is expected and is not a validation pass. Protected remote
validation still needs the protected workflow on `main`, its environment and
read-only asset runner, and branch protection; none is configured on GitHub.

## 2026-11-02 v23 fixed-matrix review

The v23 preview applies the pinned `FUN_004255d0` 8.8 coefficient conversion
in the optional picker camera. The graphics-free conversion regressions cover
the positive and asymmetric negative cases. Native vertex products,
centering/parity arithmetic, mode-2 viewport clipping, live picker state, and
row-run visibility are still separate parity gates. This update does not
change the public renderer default or diagnostic modes.

The fresh private-Xvfb/llvmpipe batch captured all 104 canonical model/variant
resources: **104 visible, zero failed**, with each recorded viewer stage
passing. Regenerate the report and tracked matrix with:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY \
  SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1 \
  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  timeout --signal=TERM --kill-after=3s 180s xvfb-run -a \
  -s '-screen 0 1024x768x24 +extension GLX +render -noreset' \
  ./build/dev/mcr_vehicle_viewer --validate-all --native-picker-camera \
    --integer-scanline-preview \
    --dat extracted/asphalt-duell/datfile.dat \
    --exe original/asphalt-duell/AsphaltDuell.exe \
    --report analysis/raw/mcr06-stage-matrix-textured-v23-20261102.json \
    --capture-all analysis/raw/mcr06-native-all-variants-v23-fixed-matrix
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v23-20261102.json \
  --capture-dir analysis/raw/mcr06-native-all-variants-v23-fixed-matrix \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md
```

The refreshed catalog and review images are under the ignored
`analysis/raw/mcr06-pr-evidence/` directory. The v23 color-only report
`mcr06-variant-color-ranking-v9-fixed-matrix-v23.json` ranks variant 8 first
for eight isolated picker rows under four hue settings. The fresh Kleinwagen
crop has Jensen–Shannon divergences 0.28935806, 0.34295757, 0.33710312, and
0.20311383. These values rank livery candidates only.

Recreate the eight-row color-only report with the isolated picker captures and
v23 viewer set:

```sh
python3 analysis/scripts/compare_mcr06_variant_color_histograms.py \
  --capture '0=analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png' \
  --capture '1=analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png' \
  --capture '2=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --capture '3=analysis/raw/runtime-traces/mcr03/followup/20261102T004930Z-864490/screen.png' \
  --capture '4=analysis/raw/runtime-traces/mcr03/followup/20261102T005122Z-865525/screen.png' \
  --capture '5=analysis/raw/runtime-traces/mcr03/followup/20261102T005311Z-866381/screen.png' \
  --capture '6=analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png' \
  --capture '7=analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png' \
  --first-dat-ids 266 279 253 292 305 344 318 331 \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v23-fixed-matrix \
  --output analysis/raw/mcr06-variant-color-ranking-v9-fixed-matrix-v23.json
```

The fixed-matrix angle sheets compare five Kleinwagen and six Straßenkreuzer
picker poses against 37-angle sweeps for variants 0 and 8. Kleinwagen mean
best-angle silhouette IoU is 0.7856 / 0.7984 (variants 0 / 8), with variant 8
higher in four of five poses. Straßenkreuzer mean is 0.7667 / 0.7664, with
variant 8 higher in four of six. Both comparisons include livery pixels and
normalize scale/framing; they do not establish the runtime variant or pixel
parity. All 104 original-image statuses remain `NOT_COMPARED`, and visibility
masks remain `NOT_APPLIED`.

The four isolated angle sweeps can be reproduced with fresh output folders:

```sh
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 0 \
  analysis/raw/mcr06-angle-sweep-model1-v0-fixed-matrix-v23
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 8 \
  analysis/raw/mcr06-angle-sweep-model1-v8-fixed-matrix-v23
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 2 0 \
  analysis/raw/mcr06-angle-sweep-model2-v0-fixed-matrix-v23
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 2 8 \
  analysis/raw/mcr06-angle-sweep-model2-v8-fixed-matrix-v23
```

The scorer inputs are the existing private isolated captures:
`analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/` for
Kleinwagen poses 52–56 seconds and
`analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/` for
Straßenkreuzer poses 53, 60, 75, 90, 105, and 115 seconds. The resulting
ignored reports are `mcr06-angle-review-model1-fixed-matrix-v23.json` and
`mcr06-angle-review-model2-fixed-matrix-v23.json`.

Reproduce the silhouette reports from the same captures and sweeps with:

```sh
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-fixed-matrix-v23 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-fixed-matrix-v23-retry1 \
  --output analysis/raw/mcr06-angle-review-model1-fixed-matrix-v23.json
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-53s.png' \
  --original-image '60s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-60s.png' \
  --original-image '75s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-75s.png' \
  --original-image '90s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-90s.png' \
  --original-image '105s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-105s.png' \
  --original-image '115s=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model2-v0-fixed-matrix-v23 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model2-v8-fixed-matrix-v23 \
  --output analysis/raw/mcr06-angle-review-model2-fixed-matrix-v23.json
```

Both scores are qualitative rankings; neither command establishes matched
projection or pixel parity.

PR #8 stays Draft. The current `main` workflow intentionally skips public CI
for Draft PRs, so `linux: SKIPPED` is the expected policy result, not a test
pass. The protected workflow is still absent from `main`; GitHub currently
reports no branch protection, `original-asset-validation` environment, or
matching self-hosted asset runner. A protected remote result cannot be
recorded until that repository infrastructure is provisioned and the
workflow is available on the default branch.

## 2026-11-02 v24 native picker vertex stage and comparison

The fresh schema-9 report is
`analysis/raw/mcr06-stage-matrix-textured-v24-native-projection-20261102.json`;
the 104 isolated viewer captures are under
`analysis/raw/mcr06-native-all-variants-v24-native-projection/`. The canonical
batch command in “Local canonical-asset run” was run with
`--native-picker-camera --integer-scanline-preview`. It recorded **104 visible,
zero failed**, with geometry, texture decode, pixel conversion, UV addressing,
material binding, texture application, component groups, generated wheel
geometry, wheel-cap UV/material, GPU draw, visible geometry, and integer
scanline stages passing for all 104 model/variant resources. The full matrix
is checked in at `analysis/evidence/MCR-06-STAGE-MATRIX.md`.

The optional scanline path now uses the evidenced 8.8 matrix coefficients,
wrapped fixed-point vertex products, rounded origin, signed-short row
coordinates, and mode-2 even parity before applying the viewer's extent fit.
It also samples indexed face textures through the recovered UV and palette
path, then performs the traced RGB565 mode-2 resolve. The viewer fit still
stands in for `FUN_004156c0` viewport offsets and clipping. Runtime wheel
transforms, row-run masks, lighting, and the original final placement remain
open. Thus all 104 source-image comparisons stay `NOT_COMPARED`, and all 104
visibility masks stay `NOT_APPLIED`.

The v24 eight-row color-only ranking can be reproduced from the isolated
picker captures and local viewer set with:

```sh
python3 analysis/scripts/compare_mcr06_variant_color_histograms.py \
  --capture '0=analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png' \
  --capture '1=analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png' \
  --capture '2=analysis/raw/runtime-traces/mcr03/followup/20261102T065320Z-1005075/picker-115s.png' \
  --capture '3=analysis/raw/runtime-traces/mcr03/followup/20261102T004930Z-864490/screen.png' \
  --capture '4=analysis/raw/runtime-traces/mcr03/followup/20261102T005122Z-865525/screen.png' \
  --capture '5=analysis/raw/runtime-traces/mcr03/followup/20261102T005311Z-866381/screen.png' \
  --capture '6=analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png' \
  --capture '7=analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png' \
  --first-dat-ids 266 279 253 292 305 344 318 331 \
  --viewer-dir analysis/raw/mcr06-native-all-variants-v24-native-projection \
  --output analysis/raw/mcr06-variant-color-ranking-v10-native-projection-v24.json
```

Variant 8 ranks first for all eight rows under all four histogram settings.
For the fresh Kleinwagen crop, its Jensen–Shannon divergences are 0.49980949,
0.51518388, 0.58227117, and 0.32113234. These are color-candidate scores,
not runtime variant identification or visual parity.

The five-pose Kleinwagen silhouette comparison uses the existing isolated
picker captures from `analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/`
and fresh 37-angle viewer sweeps:

```sh
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 0 \
  analysis/raw/mcr06-angle-sweep-model1-v0-native-projection-v24
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 1 8 \
  analysis/raw/mcr06-angle-sweep-model1-v8-native-projection-v24
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image '52s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/screen.png' \
  --original-image '53s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-53s.png' \
  --original-image '54s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-54s.png' \
  --original-image '55s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-55s.png' \
  --original-image '56s=analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/picker-56s.png' \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-native-projection-v24 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-native-projection-v24 \
  --output analysis/raw/mcr06-angle-review-model1-native-projection-v24.json
```

The mean best-angle IoU is 0.7872 for variant 0 and 0.7878 for variant 8;
variant 0 scores higher in four of five poses. These masks include livery
pixels and normalize scale and framing. The contact sheet is
`analysis/raw/mcr06-pr-evidence/vehicle-picker-kleinwagen-angle-candidates-native-projection-v24.png`.
The updated catalog, four-vehicle picker review, eight-row candidate sheet,
and 104-row variant sheet are also in that ignored directory. Those five
reviewed images are the current Draft PR attachments; they do not establish
projection, lighting, runtime selection, or pixel parity.

After the last source and regression-test edits, `cmake --build --preset dev
-j4` and `ctest --preset dev --output-on-failure` succeeded (19/19), including
the canonical 104-resource test. `cmake --build --preset core -j4` and
`ctest --preset core --output-on-failure` succeeded (17/17). Draft PR #8 stays
Draft; GitHub reports `linux: SKIPPED` under `main`'s Draft-check policy. The
protected workflow is absent from `main`, and there is no configured matching
runner, protected environment, or branch protection, so a protected remote
result remains unavailable.

## 2026-11-02 delayed selector attach follow-up

The no-debug private-Xvfb run `20261102T103241Z-1047034` reached the car picker
and captured it at 55 seconds. In run `20261102T103509Z-1047874`, GDB attached
after the picker appeared, installed a hardware breakpoint at
`FUN_0044ee10` (RVA `0x4ee10`), and continued. The target exited with
`0xc0000005` before the breakpoint fired. No selector value was recorded, and
the cause of the exit is undetermined. Detailed run evidence is in
[the MCR-06 evidence record](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md#2026-11-02-follow-up-delayed-picker-selector-probe).

The v25 stage matrix regenerated without a diff: all 104 resources pass each
viewer stage and retain `NOT_COMPARED` original-image status. Fresh local
validation passed dev CTest 19/19, including the canonical 104-resource test,
and graphics-free core CTest 17/17. PR #8 remains Draft. `main`'s Draft policy
intentionally skips public CI; GitHub reports `linux: SKIPPED`. This does not
provide the separate protected asset-runner result, which remains unavailable
because the default branch has no branch protection, matching environment,
or self-hosted runner.

## 2026-11-02 selector lookup clarification and debugger control

Fresh Ghidra evidence bound to the pinned executable
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` shows
that `FUN_0044ee10` (RVA `0x4ee10`) is a 13-entry-per-row lookup called from
`FUN_00407ce0` during scene-object initialization. Its base result or indexed
override is stored at object `+0xb00`; the lookup is not established as the
picker's input callback. The call chain, Evidence IDs, and limits are recorded
in the [primary evidence log](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md#2026-11-02-follow-up-selector-lookup-and-wow64-attach-failure) and retained in
`analysis/raw/evidence-bundles/mcr06/mcr06-selector-render-followup-20261102-v1.json`.

Private-Xvfb runs `20261102T104926Z-1050781`, `20261102T105125Z-1051657`,
and `20261102T105741Z-1054108` show a debugger-correlated failure after the
car-cycle input. Wine's detail dialog reports a WOW64 read page fault at
`0xffbc11b0`, no code at that address, and only `ntdll` frames. The immediate
detach control without cycling the car (`20261102T105332Z-1052467`) showed a
different UI state with no error dialog. This does not reveal the live
selector or prove an original-game fault. Those debugger captures remain
local and ignored; they were not added to PR attachments.

The Draft PR is based on `main` commit `33aab3a7d6fe2ecb9ac97dde84bcea93dd273ec5`,
whose Draft-PR policy intentionally skips the public `linux` check. The
current `SKIPPED` status is expected and is not a pass. Protected remote
validation is still unavailable because `main` has no protected asset
workflow, configured environment, matching self-hosted runner, or branch
protection. The v25 matrix pipeline results and `NEEDS FOLLOW-UP` recommendation
are unchanged. The following four-row angle review adds variant 0/8 viewpoint
candidates but does not change the 104-row `NOT_COMPARED` reference status.

## 2026-11-02 v25 angle review across four representative vehicles

The latest review compares isolated original picker crops for Micro, Kleinwagen,
Meloreas, and Hengst against matching-model viewer sweeps for variants 0 and 8.
Each candidate sweep has 37 yaw captures at 10-degree steps. The per-row score
report and image use each model's own sweep directory; the angle-review renderer
uses `candidate_directory` from each score row when `--candidate` is omitted.

The best-angle IoU results are 0.795740 / 0.805876 for Micro,
0.778276 / 0.788173 for Kleinwagen, 0.632629 / 0.631618 for Meloreas, and
0.809113 / 0.807461 for Hengst (variant 0 / 8). The mean is 0.7539 / 0.7583,
with two rows favoring each candidate. The candidate masks include the pale
lower faces visible under three of the reconstructed vehicles. These scores
rank viewpoint and shape candidates; the visual mismatch, unmatched lighting,
row-run visibility, and unread runtime DAT selection keep all 104 original
reference comparisons `NOT_COMPARED`.

The six sweeps added in this review were captured through the hash-checking
private-Xvfb wrapper. The Kleinwagen v25 sweeps were already present:

```sh
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 0 0 analysis/raw/mcr06-angle-sweep-model0-v0-native-viewport-v25-retry1
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 0 8 analysis/raw/mcr06-angle-sweep-model0-v8-native-viewport-v25
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 6 0 analysis/raw/mcr06-angle-sweep-model6-v0-native-viewport-v25-serial1
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 6 8 analysis/raw/mcr06-angle-sweep-model6-v8-native-viewport-v25-serial1
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 7 0 analysis/raw/mcr06-angle-sweep-model7-v0-native-viewport-v25-serial1
analysis/scripts/capture_mcr06_picker_angle_sweep.sh 7 8 analysis/raw/mcr06-angle-sweep-model7-v8-native-viewport-v25-serial1
```

The original crops and matching model sweeps are scored separately so a
vehicle is never compared against another model's sweep:

```sh
python3 analysis/scripts/score_mcr06_picker_silhouette.py --original-image 'Micro=analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png' --candidate '0=analysis/raw/mcr06-angle-sweep-model0-v0-native-viewport-v25-retry1' --candidate '8=analysis/raw/mcr06-angle-sweep-model0-v8-native-viewport-v25' --output analysis/raw/mcr06-angle-review-micro-v25.json
python3 analysis/scripts/score_mcr06_picker_silhouette.py --original-image 'Kleinwagen=analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png' --candidate '0=analysis/raw/mcr06-angle-sweep-model1-v0-native-viewport-v25' --candidate '8=analysis/raw/mcr06-angle-sweep-model1-v8-native-viewport-v25' --output analysis/raw/mcr06-angle-review-kleinwagen-v25.json
python3 analysis/scripts/score_mcr06_picker_silhouette.py --original-image 'Meloreas=analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png' --candidate '0=analysis/raw/mcr06-angle-sweep-model6-v0-native-viewport-v25-serial1' --candidate '8=analysis/raw/mcr06-angle-sweep-model6-v8-native-viewport-v25-serial1' --output analysis/raw/mcr06-angle-review-meloreas-v25.json
python3 analysis/scripts/score_mcr06_picker_silhouette.py --original-image 'Hengst=analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png' --candidate '0=analysis/raw/mcr06-angle-sweep-model7-v0-native-viewport-v25-serial1' --candidate '8=analysis/raw/mcr06-angle-sweep-model7-v8-native-viewport-v25-serial1' --output analysis/raw/mcr06-angle-review-hengst-v25.json
```

Merge the four comparison arrays for the stage-matrix renderer:

```sh
python3 - <<'PY'
import json
from pathlib import Path
paths = [Path(f'analysis/raw/mcr06-angle-review-{name}-v25.json') for name in ('micro', 'kleinwagen', 'meloreas', 'hengst')]
reports = [json.loads(path.read_text()) for path in paths]
merged = dict(reports[0])
merged['comparisons'] = [row for report in reports for row in report['comparisons']]
merged['representatives'] = ['Micro/model 0', 'Kleinwagen/model 1', 'Meloreas/model 6', 'Hengst/model 7']
merged['capture_set'] = 'v25 native viewport; per-model candidate variant 0 and 8 angle sweeps'
merged['limitations'].append('The viewer mask includes the pale polygonal lower faces visible under three candidates.')
Path('analysis/raw/mcr06-angle-review-four-representatives-native-viewport-v25.json').write_text(json.dumps(merged, indent=2) + '\n')
PY
```

The review sheet is generated without global `--candidate` overrides, so each
row reads its matching model's sweep path from the merged score report:

```sh
python3 analysis/scripts/render_mcr06_picker_angle_review.py \
  --scores analysis/raw/mcr06-angle-review-four-representatives-native-viewport-v25.json \
  --original-image 'Micro=analysis/raw/runtime-traces/mcr03/followup/20261101T211102Z-814519/screen.png' \
  --original-image 'Kleinwagen=analysis/raw/runtime-traces/mcr03/followup/20261102T042746Z-976144/screen.png' \
  --original-image 'Meloreas=analysis/raw/runtime-traces/mcr03/followup/20261101T154802Z-745637/screen.png' \
  --original-image 'Hengst=analysis/raw/runtime-traces/mcr03/followup/20261101T154133Z-743834/screen.png' \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-angle-candidates-four-representatives-native-viewport-v25.png \
  --title 'Four representative picker rows | v25 angle candidates' \
  --subtitle 'Original isolated crops vs each model’s best angle for DAT variants 0 and 8'
```

Regenerate the 104-row matrix using the merged angle report in place of the
earlier Kleinwagen-only report. The viewer stages remain 104/104 `PASS`; the
reference column remains `NOT_COMPARED` for every row.

## 2026-11-02 eight-row picker and projection stabilization

The latest isolated private-Xvfb run is
`analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/`. Its
screenshots show the picker labels at 52–80 seconds in this order: Kleinwagen,
Straßenkreuzer, Kleinlaster, Transporter, Multi, Meloreas, Hengst, Micro.
Each visible label maps to a model row through the pinned MCR-04 string table.
A later scheduled repeat remained at the main menu and is excluded from the
picker sample.
The path-filtered DAT trace has SHA-256
`1f33f68c86e4de99faa5ba0ca4eaf710b783a9df25aa008f908a04a45ac1f0f1`; it
records one full read of each row's variant-8 resource and no failed reads.
The eight reads are the final distinct-resource first reads, consecutive in
rows 0–7 at ordinals 42–49 in PID 165. Pinned setup code advances a preview
child's `+0x16cc` preload index through rows 0–7; the consumer reads each
record's `+0x10` model/variant selector and maps it to a DAT ID. The observed
order supports variant 8 being preloaded for each row in this run. A later
runtime sample confirms the live displayed row at `+0x1820` and its integer
angle at `+0x1824`; the selected renderer's face-table pointer is recorded but
not mapped back to a DAT variant. The run read none of the
visibility-selector candidate resources 0–39 or 41–50 and does not reveal the
active row-run map.

The all-variant review compares each original thumbnail with all 13 matching
viewer variants. Variant 8 ranks first in 30/32 color-histogram combinations;
`Kleinwagen` splits its four metrics evenly between variants 8 and 12. This
supports variant 8 as the leading visual candidate, with the rowwise DAT read
sequence as separate runtime/static support. Matching-model variant-8 angle sweeps produce mean normalized
silhouette IoU 0.769395 with projected-winding culling off and 0.775150 on.
Culling-on improves five rows and reduces three, so its small mixed score
change does not justify changing the 104-resource baseline from culling-off.
The supplemental scale-preserving comparison keeps viewer pixels unscaled and
aligns only each bounding-box center; mean IoU is 0.767115 off and 0.770136 on.
The selected yaw is unchanged, viewer/original bbox width ratios range
0.948–1.048, and height ratios range 0.953–1.000. This points to close model
scale with per-row center shifts, but does not recover native placement,
lighting, visibility, rasterization, or pixel parity.
One shared uniform fit across all eight rows selects scale 1.0050 and
center-relative translation (-2, 0) px. It improves mean silhouette IoU from
0.706868 to 0.717416 (+0.010548) and improves six rows; independent row-center
alignment scores 0.767115. The shared fit demonstrates a measurable global
projection adjustment while the remaining per-row gap stays visible. It is an
empirical fit, not recovered native parameters.
The per-row labels, candidate ranks, best yaw/IoU, culling delta, and capture
hashes are in the [updated stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md).
Neither metric recovers the native camera transform, lighting, rasterization,
visibility mask, or pixel parity. All 104
original-reference statuses remain `NOT_COMPARED`; all 104 visibility-mask
statuses remain `NOT_APPLIED`.

The silhouette overlay sheet uses coral for reference-only pixels, cyan for
viewer-only pixels, and white for overlap. It compares the captured projection
with the single shared fit and records each row's yaw/IoU. The PNG is ignored
under `analysis/raw/` and is attached to Draft PR #8 through `gh --attach`.

The picker row/table binding is documented with pinned EXE RVA/instruction
evidence in the [primary appearance log](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md#2026-11-02-follow-up-eight-row-runtime-picker-and-projection-review).
The comparison sheet is retained locally at
`analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/eight-model-variant-review.png`
and published to PR #8 using GitHub CLI `--attach`.

Regenerate the buffer-free read summary, including the visibly confirmed row
labels and per-screenshot hashes, then refresh the tracked matrix:

```sh
picker_run_dir=analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342
fine_yaw_dir=analysis/raw/mcr06-picker-fine-angle-v1

python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$picker_run_dir" \
  --catalog analysis/evidence/datfile-catalog.json \
  --output "$picker_run_dir/dat-read-summary.json" \
  --picker-capture '52=Kleinwagen' \
  --picker-capture '56=Straßenkreuzer' \
  --picker-capture '60=Kleinlaster' \
  --picker-capture '64=Transporter' \
  --picker-capture '68=Multi' \
  --picker-capture '72=Meloreas' \
  --picker-capture '76=Hengst' \
  --picker-capture '80=Micro'

python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image "Kleinwagen=$picker_run_dir/picker-52s.png" \
  --original-image "Straßenkreuzer=$picker_run_dir/picker-56s.png" \
  --original-image "Kleinlaster=$picker_run_dir/picker-60s.png" \
  --original-image "Transporter=$picker_run_dir/picker-64s.png" \
  --original-image "Multi=$picker_run_dir/picker-68s.png" \
  --original-image "Meloreas=$picker_run_dir/picker-72s.png" \
  --original-image "Hengst=$picker_run_dir/picker-76s.png" \
  --original-image "Micro=$picker_run_dir/picker-80s.png" \
  --candidate-source-report "$picker_run_dir/angle-review-eight-models-v8-culling-off.json" \
  --output "$picker_run_dir/angle-review-eight-models-v8-culling-off-screen-fit.json"

python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image "Kleinwagen=$picker_run_dir/picker-52s.png" \
  --original-image "Straßenkreuzer=$picker_run_dir/picker-56s.png" \
  --original-image "Kleinlaster=$picker_run_dir/picker-60s.png" \
  --original-image "Transporter=$picker_run_dir/picker-64s.png" \
  --original-image "Multi=$picker_run_dir/picker-68s.png" \
  --original-image "Meloreas=$picker_run_dir/picker-72s.png" \
  --original-image "Hengst=$picker_run_dir/picker-76s.png" \
  --original-image "Micro=$picker_run_dir/picker-80s.png" \
  --candidate-source-report "$picker_run_dir/angle-review-eight-models-v8-culling-on.json" \
  --output "$picker_run_dir/angle-review-eight-models-v8-culling-on-screen-fit.json"

python3 analysis/scripts/calibrate_mcr06_picker_projection.py \
  --original-image "Kleinwagen=$picker_run_dir/picker-52s.png" \
  --original-image "Straßenkreuzer=$picker_run_dir/picker-56s.png" \
  --original-image "Kleinlaster=$picker_run_dir/picker-60s.png" \
  --original-image "Transporter=$picker_run_dir/picker-64s.png" \
  --original-image "Multi=$picker_run_dir/picker-68s.png" \
  --original-image "Meloreas=$picker_run_dir/picker-72s.png" \
  --original-image "Hengst=$picker_run_dir/picker-76s.png" \
  --original-image "Micro=$picker_run_dir/picker-80s.png" \
  --angle-report "$picker_run_dir/angle-review-eight-models-v8-culling-off-screen-fit.json" \
  --output "$picker_run_dir/global-projection-fit-v1.json"

python3 analysis/scripts/render_mcr06_picker_projection_fit.py \
  --original-image "Kleinwagen=$picker_run_dir/picker-52s.png" \
  --original-image "Straßenkreuzer=$picker_run_dir/picker-56s.png" \
  --original-image "Kleinlaster=$picker_run_dir/picker-60s.png" \
  --original-image "Transporter=$picker_run_dir/picker-64s.png" \
  --original-image "Multi=$picker_run_dir/picker-68s.png" \
  --original-image "Meloreas=$picker_run_dir/picker-72s.png" \
  --original-image "Hengst=$picker_run_dir/picker-76s.png" \
  --original-image "Micro=$picker_run_dir/picker-80s.png" \
  --angle-report "$picker_run_dir/angle-review-eight-models-v8-culling-off-screen-fit.json" \
  --fit-report "$picker_run_dir/global-projection-fit-v1.json" \
  --output "$picker_run_dir/global-projection-fit-review.png"

python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md \
  --capture-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v25-native-viewport \
  --color-ranking-report "$picker_run_dir/variant-color-ranking.json" \
  --runtime-dat-read-report "$picker_run_dir/dat-read-summary.json" \
  --race-entry-dat-read-report analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517/dat-read-summary.json \
  --alternate-course-dat-read-report analysis/raw/runtime-traces/mcr03/followup/20261102T160102Z-1107036/dat-read-summary.json \
  --picker-angle-off-report "$fine_yaw_dir/angle-review-v8-culling-off.json" \
  --picker-angle-on-report "$fine_yaw_dir/angle-review-v8-culling-on.json" \
  --projection-fit-report "$fine_yaw_dir/global-projection-fit-v2.json"
```

The report remains tied to the canonical EXE/DAT hashes. The 104 textured
viewer rows, wheel assembly, and diagnostic modes are unchanged from v26; the
104 PPM files are byte-identical to v25. PR #8 remains Draft. The public
`linux` check is `SKIPPED` by the `main` Draft-PR policy and is not counted as
a pass. GitHub still has no protected asset runner/environment or branch
protection, so protected CI has no remote result. Recommendation remains
`NEEDS FOLLOW-UP`.

## 2026-11-02 focused 2-degree picker yaw refinement

The previous full-revolution sweeps sampled every 10°. This follow-up captured
11 variant-8 yaws at 2° spacing within ±10° of each row's previous best, for
both projected-winding culling settings. Because every prior best angle is
included in its focused window, the normalized silhouette mean is directly
comparable to the earlier full-sweep result: culling-off improves from
0.769395 to 0.775730 (+0.006335), with six rows improving, two unchanged, and
no row regressing. Culling-on improves from 0.775150 to 0.785714 (+0.010564),
with five rows improving, three unchanged, and no row regressing. At captured
viewer pixel scale, center-aligned means improve from 0.767115 to 0.774340 off
and from 0.770136 to 0.783577 on. These scores compare thresholded silhouettes;
they do not establish the runtime's yaw, visibility mask, lighting, or pixel
parity.

The shared fit remains scale 1.0050 and translation (-2, +0) pixels. Within the
focused windows, its mean silhouette score rises from 0.711344 without an added
transform to 0.726777 (+0.015433), improving seven of eight rows. The fit is
limited to the local yaw windows and is an empirical screenshot calibration,
not native camera parameters. The refreshed [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md)
contains the per-row 2° yaw scores and the 104-resource statuses.

Recreate the focused captures and comparisons under a new ignored output path
(each capture target directory must not already exist):

```sh
out_root=analysis/raw/mcr06-picker-fine-angle-reproduction
picker_run=analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342
original_args=(
  --original-image "Kleinwagen=$picker_run/picker-52s.png"
  --original-image "Straßenkreuzer=$picker_run/picker-56s.png"
  --original-image "Kleinlaster=$picker_run/picker-60s.png"
  --original-image "Transporter=$picker_run/picker-64s.png"
  --original-image "Multi=$picker_run/picker-68s.png"
  --original-image "Meloreas=$picker_run/picker-72s.png"
  --original-image "Hengst=$picker_run/picker-76s.png"
  --original-image "Micro=$picker_run/picker-80s.png"
)
for side in off on; do
  culling_args=()
  if [[ "$side" == on ]]; then culling_args+=(--culling); fi
  for entry in '0 200' '1 160' '2 320' '3 120' '4 280' '5 80' '6 240' '7 40'; do
    read -r model center <<<"$entry"
    bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh \
      "$model" 8 "$out_root/$side/model${model}-v8" \
      --focus-center "$center" "${culling_args[@]}"
  done
  candidate_args=()
  for model in {0..7}; do
    candidate_args+=(--candidate "model${model}-v8=$out_root/$side/model${model}-v8")
  done
  python3 analysis/scripts/score_mcr06_picker_silhouette.py \
    "${original_args[@]}" "${candidate_args[@]}" \
    --output "$out_root/angle-review-v8-culling-$side.json"
done
python3 analysis/scripts/calibrate_mcr06_picker_projection.py \
  "${original_args[@]}" \
  --angle-report "$out_root/angle-review-v8-culling-off.json" \
  --output "$out_root/global-projection-fit-v2.json"
python3 analysis/scripts/render_mcr06_picker_projection_fit.py \
  "${original_args[@]}" \
  --angle-report "$out_root/angle-review-v8-culling-off.json" \
  --fit-report "$out_root/global-projection-fit-v2.json" \
  --output "$out_root/global-projection-fit-review-v2.png"
```

The fine captures and overlay remain under ignored `analysis/raw/`. The PR
overlay was uploaded with GitHub CLI `--attach` and its hosted link verified.
The variant-8 ordered read evidence still supports each picker row update, but
the live selector and render-submission pointer remain unsampled. The picker
cycle read no visibility-selector candidate resource; the pinned type-0 path
conditionally invokes `FUN_0044c0c0`, while its reachability from the picker
remains unresolved because of indirect calls. This does not show that picker
visibility is skipped. All 104 references remain `NOT_COMPARED`, all masks
remain `NOT_APPLIED`, and protected remote CI remains unavailable. PR #8 stays
Draft with recommendation `NEEDS FOLLOW-UP`.

## 2026-11-02 isolated race-entry resource correlation

The runtime follow-up uses the same headless runner and a read-only pinned ISO.
The runner performs its private-Xvfb smoke before launching the game. This
sequence captures the Micro and Kleinwagen picker rows, track selection, and
race start while `MCR03_TRACE_FILE_IO=1` records DAT offsets and lengths with
read buffers suppressed:

```sh
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=120 \
MCR03_CAPTURE_DELAY_SECONDS=105 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 92 438 432 \
    --click-after 103 443 449 \
    --capture-at 70 --capture-at 80 --capture-at 95 --capture-at 115 \
    '/run/media/nerver/Asphalt Duell'
```

The recorded run is
`analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517/`.
The bounded process ended with expected timeout status 124, and repository plus
mounted EXE/DAT hashes matched after cleanup. The trace SHA-256 is
`4a4148848deff453918de31040af49d88cc2557970b14f5c6f9e8dffd20ba074`.

The buffer-free summary can be regenerated with:

```sh
entry_run=analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$entry_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '70=Micro' \
  --picker-capture '80=Kleinwagen' \
  --output "$entry_run/dat-read-summary.json"
gzip -cd "$entry_run/file-access.log.gz" | sha256sum
```

The trace records two complete reads of DAT 287 / Kleinwagen variant 8. The
second follows the track-screen OK click by 0.336 seconds. It then fully reads
visibility candidate DAT 0, the only candidate in IDs 0–39 and 41–50 read by
this run. The 115-second screenshot shows the selected yellow car at the start
line. These timings strongly support DAT 287 being loaded for the race and DAT
0 being loaded on scene entry, but they do not sample the DAT-to-render pointer,
selector pair, row-run application, or group mask. The generated stage matrix
accepts this run through `--race-entry-dat-read-report`; its 104 pipeline rows
remain unchanged, all references remain `NOT_COMPARED`, and all visibility
masks remain `NOT_APPLIED`. Keep PR #8 Draft and retain recommendation
`NEEDS FOLLOW-UP`.

## 2026-11-02 controlled course-choice visibility-resource comparison

To test whether the race-entry visibility candidate follows the vehicle or the
selected course, repeat the same isolated picker and Kleinwagen sequence, then
advance the course preview once with the right-arrow control at `(513,238)`.
The headless runner smoke test, pinned ISO check, read-only mount, private Wine
prefix, and bounded cleanup remain mandatory:

```sh
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=120 \
MCR03_CAPTURE_DELAY_SECONDS=110 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 92 438 432 \
    --click-after 98 513 238 --capture-at 101 \
    --click-after 105 443 449 --capture-at 118 \
    '/run/media/nerver/Asphalt Duell'
```

The captured run is
`analysis/raw/runtime-traces/mcr03/followup/20261102T160102Z-1107036/`.
At 101 seconds the course preview shows the desert circuit after one next-arrow
step; the 118-second isolated race-start screen shows the same yellow
Kleinwagen. The process ended at the configured timeout with status 124 after
the runner stopped its dedicated Wine prefix. The repository and mounted
EXE/DAT hashes matched.

Summarize its buffer-free read log and bind the two screenshots as follows:

```sh
course_run=analysis/raw/runtime-traces/mcr03/followup/20261102T160102Z-1107036
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$course_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '101=Track selection after one next-arrow click' \
  --picker-capture '118=Race start' \
  --output "$course_run/dat-read-summary.json"
gzip -cd "$course_run/file-access.log.gz" | sha256sum
```

The trace has 1,245 reads and no failures. It fully reads DAT 287 twice
(45,651 bytes each), matching the unchanged Kleinwagen row-1 variant-8
selection. The only visibility-selector candidate read is DAT 1, fully loaded
in 41 reads (4,026,544 bytes), first read ordinal 97 at `13:03:01.549201`.
The earlier course run, with the same vehicle sequence and no course-arrow
step, read only candidate DAT 0. The screenshots show the course preview and
race environment changing from a green hillside course to the desert circuit
while DAT 287 remains the vehicle resource loaded twice. Together, these runs
support a course-dependent visibility-resource load rather than a vehicle-only
choice. They do not reveal the selector pair, prove either payload reached the
row-run helper, or identify the active group mask. The stage-matrix renderer
validates both trace summaries, all four screenshot hashes against their
summaries, pinned asset hashes, complete vehicle/map payload reads, and the
change from DAT 0 to DAT 1.
All 104 visibility masks remain `NOT_APPLIED`.

## 2026-11-02 selected model and picker projection comparison

To reproduce the isolated run, select `Straßenkreuzer` by advancing two rows
from the initial `Kleinwagen`, then buy it, confirm the initial green/hillside
course, and capture the picker, track screen, and race start. Keep the runner
in its default headless mode; its private-Xvfb smoke test, pinned read-only
media, isolated Wine prefix, network isolation, bounded timeout, and cleanup
remain required.

```sh
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=120 \
MCR03_CAPTURE_DELAY_SECONDS=110 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --capture-at 84 --click-after 92 438 432 --capture-at 95 \
    --click-after 103 443 449 --capture-at 115 \
    '/run/media/nerver/Asphalt Duell'
```

Bind the three captures to the buffer-free trace summary:

```sh
vehicle_run=analysis/raw/runtime-traces/mcr03/followup/20261102T161245Z-1109065
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$vehicle_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '84=Straßenkreuzer' \
  --picker-capture '95=Track selection' \
  --picker-capture '115=Race start' \
  --output "$vehicle_run/dat-read-summary.json"
gzip -cd "$vehicle_run/file-access.log.gz" | sha256sum
```

The historical 0.113-second click-to-read interval relied on click-log file
modification metadata and is not independently reproducible from the retained
log, which contains no event timestamp. The trace records a second full DAT
261 read. This is the row-2 variant-8 payload; DAT 287 is read once, and
the same course selection fully reads candidate DAT 0. The trace correlates the
selected vehicle and course resources but does not sample the submitted render
pointer or prove that the visibility row-run reached the vehicle draw.

To complete the vehicle/course control pair, repeat the same two-row
Straßenkreuzer sequence, then advance the course preview once before
confirming:

```sh
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=120 \
MCR03_CAPTURE_DELAY_SECONDS=110 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --skip-trailer-after 15 \
    --click-after 37 82 110 --click-after 39 82 110 \
    --click-after 47 82 398 --click-after 49 82 398 \
    --click-after 56 530 410 --click-after 58 530 410 \
    --click-after 65 443 449 --click-after 67 443 449 \
    --click-after 78 530 373 --click-after 81 530 373 \
    --click-after 92 438 432 --click-after 98 513 238 \
    --capture-at 101 --click-after 105 443 449 --capture-at 118 \
    '/run/media/nerver/Asphalt Duell'
```

The fourth control run is
`analysis/raw/runtime-traces/mcr03/followup/20261102T162846Z-1111593/`.
Summarize its two captures:

```sh
desert_vehicle_run=analysis/raw/runtime-traces/mcr03/followup/20261102T162846Z-1111593
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$desert_vehicle_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '101=Track selection after one next-arrow click' \
  --picker-capture '118=Race start' \
  --output "$desert_vehicle_run/dat-read-summary.json"
gzip -cd "$desert_vehicle_run/file-access.log.gz" | sha256sum
```

The trace again reads DAT 261 twice and DAT 287 once, then fully reads DAT 1
(4,026,544 bytes in 41 calls); DAT 0 is absent. The second DAT 261 read starts
a historically reported 0.231 seconds after final track confirmation; this
interval also relies on file metadata and is not independently reproducible.
Together with the two Kleinwagen runs, the controlled four-case comparison holds vehicle choice
constant while changing course and holds course constant while changing the
vehicle. This supports course-dependent visibility-resource loading for both
tested vehicles. The selector pair, caller of the resource read, row-run
application, and group mask remain unknown.

Compare the row-2 variant-0 and variant-8 sweeps with the isolated picker
thumbnail. The tool verifies sweep manifests against the pinned EXE/DAT,
model/variant IDs, and capture lists before scoring silhouettes:

```sh
python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label Straßenkreuzer \
  --original-image "$vehicle_run/picker-84s.png" \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model2-v0-fixed-matrix-v23 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-20261102-retry1 \
  --fit-variant 8 \
  --output "$vehicle_run/variant-projection-fit.json" \
  --overlay "$vehicle_run/variant-projection-fit.png"
```

For this capture, shape-normalized IoU is 0.790159 for variant 0 and 0.788671
for variant 8, so normalized shape alone cannot distinguish them. At captured
viewer scale after bounding-box centering, variant 8 scores 0.779269 and
variant 0 scores 0.293905. Variant 8's unit projection scores 0.766535; a
local yaw/scale/translation fit scores 0.805068, an improvement of 0.038533.
The single-image fit is diagnostic and does not recover native camera
parameters or establish pixel parity.

Regenerate the tracked stage matrix with the selected-car read and projection
reports in addition to the prior 104-resource and course-selection reports:

```sh
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json \
  --output analysis/evidence/MCR-06-STAGE-MATRIX.md \
  --capture-dir analysis/raw/mcr06-native-all-variants-v26-angle-trace \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v25-native-viewport \
  --color-ranking-report analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/variant-color-ranking.json \
  --runtime-dat-read-report analysis/raw/runtime-traces/mcr03/followup/20261102T135021Z-1083342/dat-read-summary.json \
  --race-entry-dat-read-report analysis/raw/runtime-traces/mcr03/followup/20261102T154348Z-1104517/dat-read-summary.json \
  --alternate-course-dat-read-report analysis/raw/runtime-traces/mcr03/followup/20261102T160102Z-1107036/dat-read-summary.json \
  --alternate-vehicle-dat-read-report "$vehicle_run/dat-read-summary.json" \
  --alternate-vehicle-course-dat-read-report "$desert_vehicle_run/dat-read-summary.json" \
  --selected-model-projection-report "$vehicle_run/variant-projection-fit.json" \
  --picker-angle-off-report analysis/raw/mcr06-picker-fine-angle-v1/angle-review-v8-culling-off.json \
  --picker-angle-on-report analysis/raw/mcr06-picker-fine-angle-v1/angle-review-v8-culling-on.json \
  --projection-fit-report analysis/raw/mcr06-picker-fine-angle-v1/global-projection-fit-v2.json
```

The regenerated matrix keeps all 104 pipeline rows at `PASS`, visibility masks
at `NOT_APPLIED`, and original-image references at `NOT_COMPARED`. The local
104 PPM captures remain byte-identical to v25. PR #8 stays Draft; `linux` is
`SKIPPED` under the updated `main` Draft policy and is not treated as a pass.

## 2026-11-02 preliminary three-frame picker review

Run `20261102T163936Z-1113987` captures the visibly selected `Straßenkreuzer`
at 84, 87, and 90 seconds in one isolated session. The private-Xvfb smoke and
canonical media hash checks passed. The Wine process ended at its configured
95-second limit (status 124); all three captures and the buffer-free trace
were written before cleanup. The trace has 1,120 reads, zero failures, and
fully reads both DAT 261 (row 2, variant 8 candidate) and DAT 287 (row 1,
variant 8 candidate). Since the picker reads multiple rows, this is
corroborating resource-load evidence rather than a live renderer-pointer
observation.

Reproduce the capture and trace summary with:

```sh
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=95 \
MCR03_CAPTURE_DELAY_SECONDS=84 MCR03_CAPTURE_SCREEN=1 \
bash analysis/scripts/run-mcr03-wine.sh \
  --skip-trailer-after 15 \
  --click-after 37 82 110 --click-after 39 82 110 \
  --click-after 47 82 398 --click-after 49 82 398 \
  --click-after 56 530 410 --click-after 58 530 410 \
  --click-after 65 443 449 --click-after 67 443 449 \
  --click-after 78 530 373 --click-after 81 530 373 \
  --capture-at 84 --capture-at 87 --capture-at 90 \
  '/run/media/nerver/Asphalt Duell'

picker_run=analysis/raw/runtime-traces/mcr03/followup/20261102T163936Z-1113987
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$picker_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '84=Straßenkreuzer' \
  --picker-capture '87=Straßenkreuzer' \
  --picker-capture '90=Straßenkreuzer' \
  --output "$picker_run/dat-read-summary.json"
```

Compare both candidate variants at viewer-captured scale and normalized
silhouette scale:

```sh
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image "84s=$picker_run/picker-84s.png" \
  --original-image "87s=$picker_run/picker-87s.png" \
  --original-image "90s=$picker_run/picker-90s.png" \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model2-v0-fixed-matrix-v23 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-20261102-retry1 \
  --output "$picker_run/time-series-angle-score.json"
```

Variant 8's best-fit yaw advances 120° per three-second interval (120°, 240°,
then 0°), consistent with roughly 40°/second rotation. The sampled yaw is
inferred at 10° sweep resolution and the 87-second frame has a near-symmetric
60° alternative. Against the same original frames, variant 8's best
captured-scale IoUs are 0.779269, 0.849005, and 0.838763; variant 0's are
0.293905, 0.223086, and 0.267115. The scale-preserving metric independently
chooses each variant's best angle and center-aligns only its bounding box, so
it is not a native screen-placement or pixel-parity score.

Compare the same variant-8 poses with culling off and on:

```sh
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image "84s=$picker_run/picker-84s.png" \
  --original-image "87s=$picker_run/picker-87s.png" \
  --original-image "90s=$picker_run/picker-90s.png" \
  --candidate 'variant8-culling-off=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-20261102-retry1' \
  --candidate 'variant8-culling-on=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-culling-on-20261102-retry1' \
  --output "$picker_run/time-series-visibility-score.json"
```

At matched poses 120°, 240°, and 0°, culling-on IoU changes by +0.019475,
−0.026312, and +0.005845 against culling-off. It has no consistent advantage,
so this short sample alone does not justify switching the culling-off
104-resource baseline or marking any mask applied. The matrix remains 104/104
viewer-stage `PASS`, 104 `NOT_APPLIED` visibility masks, and 104 `NOT_COMPARED`
original-image rows. The rotating picker and variant-8 size match improve
projection evidence. A later process-memory sample reads the live row and
integer angle and identifies the selected renderer's face table; its DAT
variant, exact frame-synchronized yaw, course row-run mask, and matched
textured pixels remain open.

## Repeat: one-second picker and visibility review

The preliminary run above was not stable enough to infer a rotation rate: its
87- and 90-second captures omit the backdrop and preview border. Repeat the
same menu sequence with seven one-second captures. Run
`20261102T164556Z-1115494` keeps the backdrop and preview border visible for all
frames, so it supersedes the first run's angle-rate and culling conclusion.
The first run's missing-backdrop frames remain an unresolved cross-run
discrepancy; they do not establish a native visibility mask.

```bash
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=97 \
MCR03_CAPTURE_DELAY_SECONDS=84 MCR03_CAPTURE_SCREEN=1 \
bash analysis/scripts/run-mcr03-wine.sh \
  --skip-trailer-after 15 \
  --click-after 37 82 110 --click-after 39 82 110 \
  --click-after 47 82 398 --click-after 49 82 398 \
  --click-after 56 530 410 --click-after 58 530 410 \
  --click-after 65 443 449 --click-after 67 443 449 \
  --click-after 78 530 373 --click-after 81 530 373 \
  --capture-at 84 --capture-at 85 --capture-at 86 --capture-at 87 \
  --capture-at 88 --capture-at 89 --capture-at 90 \
  '/run/media/nerver/Asphalt Duell'

picker_run=analysis/raw/runtime-traces/mcr03/followup/20261102T164556Z-1115494
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$picker_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '84=Straßenkreuzer' \
  --picker-capture '85=Straßenkreuzer' \
  --picker-capture '86=Straßenkreuzer' \
  --picker-capture '87=Straßenkreuzer' \
  --picker-capture '88=Straßenkreuzer' \
  --picker-capture '89=Straßenkreuzer' \
  --picker-capture '90=Straßenkreuzer' \
  --output "$picker_run/dat-read-summary.json"

image_args=()
for second in {84..90}; do
  image_args+=(--original-image "${second}s=$picker_run/picker-${second}s.png")
done
python3 analysis/scripts/score_mcr06_picker_silhouette.py "${image_args[@]}" \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model2-v0-fixed-matrix-v23 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-20261102-retry1 \
  --output "$picker_run/time-series-angle-score.json"
python3 analysis/scripts/score_mcr06_picker_silhouette.py "${image_args[@]}" \
  --candidate 'variant8-culling-off=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-20261102-retry1' \
  --candidate 'variant8-culling-on=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-culling-on-20261102-retry1' \
  --output "$picker_run/time-series-visibility-score.json"
```

Both model-2 candidates rank the same pose in each frame: 60°, 80°, 100°,
130°, 150°, 170°, and 200°. This shows changing picker pose; the capture
schedule and ten-degree sweep do not establish the game's angle field or an
exact rotation rate. Variant 8's mean best captured-scale IoU is 0.800952,
compared with 0.263826 for variant 0, while normalized shape means are 0.808433
and 0.831808 respectively. Scale matching supports variant 8, while shape
alone does not.

At those same poses, culling-on improves normalized IoU in six of seven frames
(mean +0.011764) and captured-scale IoU in all seven (mean +0.013180). It is a
closer silhouette candidate for this selected model/variant. This does not
prove global culling or the game's selector-based row-run mask. Keep all 104
pipeline rows and their current culling-off status unchanged until this
comparison generalizes and the native mask is observed.

## Focused picker row, angle, and face-table sample

The read-only process snapshot is retained at
`analysis/raw/runtime-traces/mcr03/followup/20261102T175204Z-1130935/runtime-picker-selection-angle.json`.
It records the live row, raw integer angle bits, selected preview entry, and
row-specific face-table pointers. The associated buffer-free file trace has
SHA-256
`96eab4ddc3a708a46727cd21d54aa00e7058363ac8cf398ccc2908c6c01c3aa0`.
`angle_1824_degrees` in that raw JSON is a mistakenly formatted float; use the
`angle_1824_bits` values as unsigned integer degrees. The process-memory read
was collected directly from the isolated game process; the runner does not
yet package that read as an automatic command.

Reproduce the headless picker screenshots and DAT trace with the same menu
sequence. The runner performs its isolation smoke and pinned media checks
before launch:

```bash
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=58 \
MCR03_CAPTURE_DELAY_SECONDS=38 MCR03_CAPTURE_SCREEN=1 \
bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 23 320 240 --click-after 26 82 110 \
  --click-after 29 80 398 --click-after 32 530 410 \
  --click-after 35 443 449 --click-after 38 530 373 \
  --click-after 42 530 373 \
  --capture-at 38 --capture-at 41 --capture-at 45 --capture-at 49 \
  '/run/media/nerver/Asphalt Duell'

picker_run=analysis/raw/runtime-traces/mcr03/followup/<new-run-id>
python3 analysis/scripts/summarize_mcr03_dat_reads.py \
  --run-dir "$picker_run" \
  --catalog analysis/evidence/datfile-catalog.json \
  --picker-capture '38=Micro' \
  --picker-capture '41=Kleinwagen' \
  --picker-capture '45=Straßenkreuzer' \
  --picker-capture '49=Straßenkreuzer' \
  --output "$picker_run/dat-read-summary.json"
```

Regenerate the row-matched silhouette reports separately so candidate sweeps
cannot cross vehicle rows:

```bash
python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image 'Kleinwagen=analysis/raw/runtime-traces/mcr03/followup/20261102T175204Z-1130935/picker-41s.png' \
  --candidate '0=analysis/raw/mcr06-angle-sweep-model1-v0-native-viewport-v25' \
  --candidate '8=analysis/raw/mcr06-angle-sweep-model1-v8-native-viewport-v25' \
  --output analysis/raw/mcr06-picker-focus-row1-20261102.json

python3 analysis/scripts/score_mcr06_picker_silhouette.py \
  --original-image 'Straßenkreuzer=analysis/raw/runtime-traces/mcr03/followup/20261102T175204Z-1130935/picker-49s.png' \
  --candidate '0=analysis/raw/mcr06-angle-sweep-model2-v0-calibrated-20261102' \
  --candidate '8=analysis/raw/mcr06-angle-sweep-model2-v8-runtime-picker-20261102-retry1' \
  --output analysis/raw/mcr06-picker-focus-row2-20261102.json
```

Combine the row-matched reports by concatenating their `comparisons` arrays:

```bash
python3 - <<'PY'
import json
from pathlib import Path

paths = [
    'analysis/raw/mcr06-picker-focus-row1-20261102.json',
    'analysis/raw/mcr06-picker-focus-row2-20261102.json',
]
reports = [json.loads(Path(path).read_text()) for path in paths]
review = dict(reports[0])
review['comparisons'] = [
    comparison
    for report in reports
    for comparison in report['comparisons']
]
review['comparison_status'] = 'row-matched focused picker review'
review['limitations'] = list(dict.fromkeys(
    limitation
    for report in reports
    for limitation in report['limitations']
)) + ['Viewer best-fit angles are independently selected and may differ from the runtime angle.']
Path('analysis/raw/mcr06-picker-focus-review-20261102.json').write_text(
    json.dumps(review, indent=2) + '\n'
)
PY
```

Render the combined report with:

```bash
python3 analysis/scripts/render_mcr06_picker_angle_review.py \
  --scores analysis/raw/mcr06-picker-focus-review-20261102.json \
  --original-image 'Kleinwagen=analysis/raw/runtime-traces/mcr03/followup/20261102T175204Z-1130935/picker-41s.png' \
  --original-image 'Straßenkreuzer=analysis/raw/runtime-traces/mcr03/followup/20261102T175204Z-1130935/picker-49s.png' \
  --output analysis/raw/mcr06-picker-focus-review-20261102.png \
  --title 'MCR-06 Picker Stabilization' \
  --subtitle 'Runtime row/angle sampled; row-matched best-fit variants 0 and 8'
```

The reports use independently selected best-fit yaw and compare binary
silhouettes. The original screenshot/state pair is not frame-locked, and the
comparison does not match native lighting, visibility masks, placement, or
textured pixels. Keep the full 104-resource reference column
`NOT_COMPARED` and visibility column `NOT_APPLIED`.

## Focused live picker selection and pose follow-up

An earlier isolated process-memory probe verifies material selection for
representative rows 0–2. It reads the selected renderer's descriptor sample
pointers and compares every live indexed sample with all 13 DAT variants for
that model. The complete sample sets uniquely match variant 8: Micro / DAT
274 (8 textures), Kleinwagen / DAT 287 (8 textures), and Straßenkreuzer / DAT
261 (7 textures). In these picker frames the renderer mask is `0x6`, 240 row
records are readable, every row flag is zero, and the mask suppresses none.
This picker probe does not byte-match the full live geometry allocation. A
separate race-memory follow-up reads the active row arrays and mask, but
does not directly link DAT 0/1/2 bytes to the shared view-map builder.

Run the pinned row and material probe with:

```bash
analysis/scripts/probe_mcr06_picker_material_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell'
```

The current script runs the standard private-Xvfb isolation smoke and hash
checks, captures rows 0–7, reads process memory without writing to it, and
records addresses, state, match results, and sample hashes. The historical
three-row report above is from the earlier script revision; the full-row run
is documented below. Reports are stored under the ignored runtime-trace
directory.

Regenerate the row-0/1 pose-window scores from those original screenshots and
the pinned viewer sweeps:

```bash
python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label Micro \
  --original-image analysis/raw/runtime-traces/mcr03/followup/20261102T183755Z-1141251/picker-38s.png \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model0-v0-native-viewport-v25-retry1 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model0-v8-native-viewport-v25 \
  --fit-variant 8 --pose-angle 238 --yaw-radius 5 \
  --fit-scale-min 0.75 --fit-scale-max 1.25 --fit-scale-step 0.005 \
  --fit-x-radius 18 --fit-y-radius 14 \
  --output analysis/raw/mcr06-picker-runtime-row0-20261102.json \
  --overlay analysis/raw/mcr06-picker-runtime-row0-20261102.png

python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label Kleinwagen \
  --original-image analysis/raw/runtime-traces/mcr03/followup/20261102T183755Z-1141251/picker-41s.png \
  --candidate 0=analysis/raw/mcr06-angle-sweep-model1-v0-native-viewport-v25 \
  --candidate 8=analysis/raw/mcr06-angle-sweep-model1-v8-native-viewport-v25 \
  --fit-variant 8 --pose-angle 348 --yaw-radius 5 \
  --output analysis/raw/mcr06-picker-runtime-row1-20261102.json \
  --overlay analysis/raw/mcr06-picker-runtime-row1-20261102.png
```

The viewer sweeps use 10° steps, so their nearest poses are 240° and 350°.
Variant 0 is slightly closer to the original silhouette at those poses for
both rows; a fixed-yaw bounded fit of variant 8 reaches IoU 0.616182 for Micro
and 0.672020 for Kleinwagen. This difference is consistent with open
projection, scale, visibility, lighting, and rasterization terms. The local
fit is diagnostic and does not alter the v26 pipeline.

The row-2 two-degree score reports and corrected comparison sheet are
regenerated with:

```bash
python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label 'Straßenkreuzer' \
  --original-image analysis/raw/runtime-traces/mcr03/followup/20261102T181754Z-1136256/picker-45s.png \
  --candidate 0=analysis/raw/mcr06-runtime-pose-114-model2-v0-20261102 \
  --candidate 8=analysis/raw/mcr06-runtime-pose-114-model2-v8-20261102 \
  --fit-variant 8 --yaw-radius 2 \
  --fit-scale-min 0.75 --fit-scale-max 1.25 --fit-scale-step 0.005 \
  --fit-x-radius 18 --fit-y-radius 14 \
  --output analysis/raw/mcr06-picker-runtime-pose-114-20261102.json

python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label 'Straßenkreuzer' \
  --original-image analysis/raw/runtime-traces/mcr03/followup/20261102T181754Z-1136256/picker-49s.png \
  --candidate 0=analysis/raw/mcr06-runtime-pose-286-model2-v0-20261102 \
  --candidate 8=analysis/raw/mcr06-runtime-pose-286-model2-v8-20261102 \
  --fit-variant 8 --yaw-radius 2 \
  --fit-scale-min 0.75 --fit-scale-max 1.25 --fit-scale-step 0.005 \
  --fit-x-radius 18 --fit-y-radius 14 \
  --output analysis/raw/mcr06-picker-runtime-pose-286-20261102.json

python3 analysis/scripts/render_mcr06_picker_runtime_pose_review.py
```

## Focused live race renderer and course row-runs

The race probe follows the pinned assembly's two-array layout. `FUN_004137a0`
stores the row-record pointer array at `+0x29c` and the parallel per-row
run-word-count array at `+0x2a0` (VAs `0x4137c3` and `0x4137b4`). Its loop loads
the row count and record pointer at VAs `0x4137fd`–`0x41380e`; the count steps
by three 16-bit words for each six-byte run record. `FUN_004142e0` tests each
record flag against the live `+0x2a4` mask at VA `0x41476e`.

Run both courses under the standard isolated runner:

```bash
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course initial

python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course initial --select-micro

python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course desert

python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next

python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' --course second-next --advance-race-start
```

The probe requires the read-only hash-pinned ISO, runs the private-Xvfb smoke,
and stops the game at the configured 120-second timeout. It scans bounded
private writable memory and records no raw texture bytes. By default it
compares live descriptors with row 2's 13 variants; `--select-micro` changes
the picker selection to row 0 and compares against that row's variants. It
reads the race renderer after the scheduled screenshot stabilizes, so the
image and memory state are near in time, not frame-locked.

The paired runtime results are:

| Course | Race clock | DAT reads | Live material | Mode / height | Rows / runs | Flags | Mask / suppressed |
| --- | ---: | --- | --- | --- | --- | --- | --- |
| Initial green/hillside | 8.00s | DAT 0 fully read; DAT 261 read twice | Variant 8, 7/7 exact | 1 / 36 | 36 / 122 | 0: 55; 1: 67 | `0x6` / 0 |
| Initial green/hillside, Micro row 0 | 8.62s | DAT 0 fully read; DAT 274 read twice; DAT 287 once | Variant 8, 8/8 exact | 1 / 30 | 30 / 46 | 0: 30; 1: 16 | `0x6` / 0 |
| Desert after one arrow step | 7.67s | DAT 1 fully read; DAT 261 read twice | Variant 8, 7/7 exact | 1 / 36 | 36 / 90 | 0: 45; 1: 45 | `0x6` / 0 |
| Course after two arrow steps | 9.52s | DAT 2 fully read; DAT 261 read twice; DAT 287 once | Variant 8, 7/7 exact | 1 / 36 | 36 / 121 | 0: 54; 1: 67 | `0x6` / 0 |
| Two-arrow repeat with earlier confirmation | 11.14s | DAT 2 fully read; DAT 261 read twice; DAT 287 once | Variant 8, 7/7 exact | 1 / 36 | 36 / 121 | 0: 54; 1: 67 | `0x6` / 0 |

The DAT summaries report zero failed reads. DAT 0 is 3,088,384 bytes in 31
reads; DAT 1 is 4,026,544 bytes in 41 reads; DAT 2 is 3,430,440 bytes in 35
reads. Both DAT 2 runs read DAT 261 twice and DAT 287 once. All four samples
have 36 readable rows and no invalid records. The repeated DAT 2 sample at
11.14s retains the same 121 runs and flags as the 9.52s sample. The clocks and
course choices differ, so the 122/90/121/121 counts are course-correlated, not
a causal comparison of DAT payloads. Flags 0/1 do not overlap mask `0x6`, and
no run is suppressed. A first two-arrow sample at 6.38s had mask `0x7` and 36
invalid row records; it is excluded as a transition sample. The stable runs
confirm that the race renderer exposes row arrays and a group mask, but do not
link DAT 0/1/2 to the shared view-map builder or show an applied suppressing
run.

The matched initial-course Micro run (`20261102T205545Z-1172197`) also fully
reads DAT 0 and matches all eight live material buffers to DAT 274 / variant
8. At HUD 8.62s its renderer has 30 valid rows and 46 runs; the row-2 DAT 261
sample on the same course has 36 valid rows and 122 runs at HUD 8.00s. Both
use mask `0x6`, contain only flags 0/1, and suppress no runs. The DAT 0 course
resource is therefore observed with both selected cars, while the different
race phase and model geometry prevent attributing the count difference only
to the vehicle choice. Reproduce the matched sample with:

```bash
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' \
  --course initial --select-micro
```

The visually confirmed 90-second Micro picker capture has SHA-256
`d0a4986d4e46db23cb56e085216ecd7a3f60adf5f891f8f0d73c4c0dfded9b14`; the
race screenshot at 115 seconds (HUD 8.62s) has SHA-256
`18a7937663440bb69b0e4421b1177b7e874827093300a9da75d162bf691b53df`. The
buffer-free DAT trace SHA-256 is
`2763a24ede123d2fbc1fa5b604a77d9c071c319c93d37346cc523f3f9f77de70`, with
zero failed reads. The private Xvfb smoke passed, post-run canonical hashes
matched, and Wine ended at the 120-second timeout (124). Full report hashes
and the bounded interpretation are in the [appearance evidence](../analysis/evidence/MCR-06-VEHICLE-APPEARANCE.md#2026-11-02-matched-initial-course-micro-race-visibility-sample).

The stable two-arrow capture is run `20261102T195154Z-1157612`. Its screenshot
SHA-256 is `28d98848353656a11361d1074432201e8768eb3a8fff50eedab7ac7bcb22568e`;
the buffer-free DAT trace SHA-256 is
`0064ec6ae1792c044061bbd1be4f04917aa2763839d7e6a4c562a0cc79bf7`. It passed
the private-Xvfb isolation smoke; post-run hashes for the repository and
mounted executable/DAT matched their canonical values. The bounded Wine
session ended at its configured timeout (124).

The later-clock repeat is run `20261102T200859Z-1160680`; the two-arrow
course selector was confirmed two seconds earlier while the race screenshot
remained scheduled at 118s. Its screenshot SHA-256 is
`589934459d9ec73ddb0cfacd945e33c635dc956e88f5c5cce4ad8ee6a9fea89a`; the
buffer-free DAT trace SHA-256 is
`9e04631205f55c304fa7a6590c1cb4f5fa818d266d644efea88200bc2a9aaa85`. It
passed the private-Xvfb smoke; post-run hashes for the repository and mounted
executable/DAT matched their canonical values, then the bounded session ended
at the configured timeout (124). The row-run table matches the prior DAT 2
capture.

The visible course-context sheet is generated with:

```bash
python3 analysis/scripts/render_mcr06_race_visibility_comparison.py \
  --initial-image analysis/raw/runtime-traces/mcr03/followup/20261102T191339Z-1149190/picker-115s.png \
  --desert-image analysis/raw/runtime-traces/mcr03/followup/20261102T192245Z-1151247/picker-116s.png \
  --second-next-image analysis/raw/runtime-traces/mcr03/followup/20261102T195154Z-1157612/picker-118s.png
```

The regenerated sheet uses the three exact screenshot files sampled by the
memory probes (115s, 116s, and 118s). It shows course context; the images are
not a pixel-matched comparison, and the sheet is not the source of row-run
counts.

The row-2 pose samples and the live material-probe run are separate; the
rendered sheet labels this boundary. All 104 viewer-stage statuses remain
`PASS`, the viewer course-visibility stage remains `NOT_APPLIED` for all 104
resources, and all original-image rows remain `NOT_COMPARED`. PR #8 remains
Draft. The public `linux` check is skipped by the updated `main` Draft-PR
policy; no protected remote CI result is available.

## 2026-11-02 full-row picker selection and pose review

The expanded isolated probe captures each picker row once, samples the live
row and integer angle at the embedded child, then follows the selected
renderer descriptors and compares every indexed buffer with all 13 variants
for that model. Reproduce it with the standard runner and read-only pinned ISO:

```bash
python3 analysis/scripts/probe_mcr06_picker_material_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell'
```

Run `20261102T193133Z-1152911` passed the private-Xvfb isolation smoke; the
post-run repository and mounted EXE/DAT hashes matched the pinned values. The
bounded session ended at its configured timeout with Wine status 124. The report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json`;
its buffer-free DAT summary reports zero failed reads. Rows 0–7 each matched
variant 8 across every sampled texture buffer: Micro 8/8, Kleinwagen 8/8,
Straßenkreuzer 7/7, Kleinlaster 8/8, Transporter 7/7, Multi 5/5, Meloreas
8/8, and Hengst 5/5. The same selected picker renderers report mask `0x6`,
240 readable row-run records, all flags zero, and zero suppressed rows.
Screenshots and memory samples are close in time but not frame-locked; the
process report retains screenshot and sample hashes without raw texture bytes.

Pose-centered comparison reports for all eight rows are listed in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#eight-row-runtime-selection-and-picker-projection-review).
For rows 3–5, capture focused two-degree viewer windows around the sampled
runtime angles with:

```bash
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 3 0 analysis/raw/mcr06-picker-runtime-fit-row3-v0 --focus-center 312 --focus-radius 2
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 3 8 analysis/raw/mcr06-picker-runtime-fit-row3-v8 --focus-center 312 --focus-radius 2
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 4 0 analysis/raw/mcr06-picker-runtime-fit-row4-v0 --focus-center 110 --focus-radius 2
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 4 8 analysis/raw/mcr06-picker-runtime-fit-row4-v8 --focus-center 110 --focus-radius 2
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 5 0 analysis/raw/mcr06-picker-runtime-fit-row5-v0 --focus-center 272 --focus-radius 2
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 5 8 analysis/raw/mcr06-picker-runtime-fit-row5-v8 --focus-center 272 --focus-radius 2
```

The score reports compare each original picker screenshot with its own row's
variant-0 and variant-8 candidates. Variant-8 local fits use scale 0.75–1.25
in 0.01 steps and translation within ±8 pixels. The overlays for rows 3–5 are
reproduced with:

```bash
python3 analysis/scripts/render_mcr06_runtime_projection_review.py \
  --probe-json analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json \
  --output analysis/raw/mcr06-runtime-projection-review-rows3-5-20261102.png

python3 analysis/scripts/render_mcr06_picker_runtime_row_matrix.py \
  --probe-json analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json \
  --output analysis/raw/mcr06-picker-runtime-row-matrix-20261102.png

python3 analysis/scripts/render_mcr06_picker_runtime_projection_all_rows.py \
  --probe-json analysis/raw/runtime-traces/mcr03/followup/20261102T193133Z-1152911/runtime-picker-material-visibility-probe.json \
  --output analysis/raw/mcr06-picker-runtime-projection-all-rows-20261102.png
```

The all-row overlay puts each original silhouette beside its bounded variant-8
fit and prints the measured IoU gain. The screen-fit searches improve
variant-8 silhouette IoU for all eight captures. Several nearest unadjusted
views still favor variant 0 slightly, which shows that the direct material
match and the silhouette score answer different questions. These are
shape-only diagnostics: no textured pixels, lighting, native placement, or
rasterization parity are claimed. The 104-row
viewer pipeline remains unchanged at 104/104 `PASS`; the per-resource course
visibility stage remains `NOT_APPLIED` and the original-image matrix remains
`NOT_COMPARED`.

## 2026-11-02 Micro row-0 live selection and visibility check

Run `20261102T204404Z-1169334` repeats the two-arrow course choice after
selecting Micro (picker row 0) with two left-arrow clicks from the captured
default row 2. The 90-second picker capture contains the Micro model label and
sprite but an incomplete black backdrop, so it is retained only as row
selection evidence and is excluded from projection scoring. Reproduce the
race sample with the pinned read-only ISO:

```sh
python3 analysis/scripts/probe_mcr06_race_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell' \
  --course second-next --advance-race-start --select-micro --drive-forward
```

At the 118-second screenshot (HUD 11.50s), the live renderer matches all eight
sampled indexed buffers to variant 8 for row 0 / DAT 274; DAT IDs 266–278 are
the 13 row-0 variants. The mode-1 renderer reports 30 readable rows, 45 total
runs (flags 0:30, 1:15), mask `0x6`, and zero suppressed runs. The same run
fully reads course DAT 2 (3,430,440 bytes in 35 reads), first-reads DAT 274
(37,064 unique bytes), and reads DAT 287 once. The isolated smoke passed,
repository and mounted EXE/DAT post-run hashes matched the pinned values, the
DAT read summary reports zero failed reads, and Wine exited at its configured
120-second timeout (124). The screenshot SHA-256 is
`d8faebc75b243a9e1c860c140a4927a1b173e2ad826a718cbb163088cdf20fec`; the
buffer-free trace SHA-256 is
`d0e6fa7a5a5f6b6604daa2ea2c0faa01e9199b5ec548030dde7941ade054f9f2`.

The manual's configuration example identifies Up as Gas. The private X11
helper confirms the 3-second Up hold reached the focused game window at runner
second 114, with key release before the timeout. The active binding was not
verified in the game's controls UI. Against the same-run 112-second frame, the
vehicle ROI `(270,180)-(390,260)` changes by zero pixels at 115s during the
hold and at 118s and 119s after release. Full viewport pixel differences at
those samples are 676, 659, and 665 pixels, confined to the HUD/start-light
region. This records no visible car movement in the sampled frames; it does
not prove that the game applied or rejected the input. The pixel comparison
JSON is
`analysis/raw/runtime-traces/mcr03/followup/20261102T204404Z-1169334/micro-up-hold-pixel-comparison.json`
(SHA-256
`b219089ab1e7b3eec3d1c4d2be04498380c7106518467743e031f094745abae2`). The
memory report is
`analysis/raw/runtime-traces/mcr03/followup/20261102T204404Z-1169334/runtime-race-renderer-visibility-probe.json`
(SHA-256
`2016f7aa2f7c62836f7e04c80d9f5b58323a5b7d05937d0b9b50e814b4326fd1`).

This adds a directly selected row-0 race material and visibility sample; it
does not change the 104-resource pipeline results. All 14 required viewer
stages remain `PASS` for 104/104, all course visibility stages remain
`NOT_APPLIED`, and all original-image comparison rows remain `NOT_COMPARED`.
PR #8 remains Draft; the updated `main` Draft policy skips the `linux` check.

## 2026-11-02 direct runtime face-metadata and picker-pose follow-up

Run `20261102T211925Z-1176495` visually confirms picker rows 0–7 and directly
matches every live texture set to the corresponding row's variant 8. It also
compares the source selector byte at DAT face `+28` with live internal face
`+0x2c`, and the source post-texture group sequence with the live group array.
Both prefixes match byte for byte across all eight rows. Live counts equal
source faces plus 52, and each face-flags pointer is exactly `face_count × 52`
bytes beyond its face-table pointer. The comparison stores hashes and mismatch
indices only. This does not compare vertex coordinates, corner indices, UVs,
colors, or generated-face contents.

The pinned private runner command for a fresh all-row sample is:

```sh
python3 analysis/scripts/probe_mcr06_picker_material_visibility.py \
  --iso '/run/media/nerver/Asphalt Duell'
```

Audit the captured report against the v26 schema-9 matrix and pinned hashes:

```sh
python3 analysis/scripts/verify_mcr06_runtime_mesh_counts.py \
  --runtime-probe analysis/raw/runtime-traces/mcr03/followup/20261102T211925Z-1176495/runtime-picker-material-visibility-probe.json \
  --stage-report analysis/raw/mcr06-stage-matrix-textured-v26-angle-trace-20261102.json \
  --output analysis/raw/runtime-traces/mcr03/followup/20261102T211925Z-1176495/runtime-mesh-count-audit.json
```

The audit reports eight verified rows, 52 generated-face count difference per
row, 52-byte face-record stride, and eight exact metadata-prefix matches. Its
runtime report SHA-256 is
`4519d76b4ccf9c5361fc34ab8c26dbc58a8f359ecb99fa4021e4910eebd3cb78`; the
audit SHA-256 is
`75e5129290d959b507124d64c97eaec2f4282f11dca2d205800443ff0e20f8eb`.
Focused parser/comparison and audit coverage passes with:

```sh
python3 tests/test_mcr06_picker_face_metadata.py
python3 tests/test_mcr06_runtime_mesh_count_audit.py
```

### Multi row-5 pose refinement

For the current row-5 screenshot, the viewer's exact 256° yaw scores 0.542791
at unit transform and 0.569803 after a bounded fit. A focused sweep around the
best 10° candidate refines the highest silhouette match to viewer yaw 228°;
the unit pixel-scale IoU is 0.750415 and a local fit reaches 0.861749 at scale
1.000 and translation (-4, 0) pixels. A second isolated screenshot at live
angle 272° refines to viewer yaw 244° (also a -28° difference), with unit IoU
0.743745 and local-fit IoU 0.816766. These are repeated empirical
angle-to-silhouette relationships, not a recovered native yaw formula. The
samples are near-synchronous but not frame-locked, so the next projection
check should synchronize renderer state and the captured frame before changing
the native-camera path.

The 11-frame focused sweep is captured with:

```sh
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 5 8 \
  analysis/raw/mcr06-picker-runtime-fit-row5-v8-live-bestpose230 \
  --focus-center 230 --focus-radius 10
```

The scoring tool now accepts contiguous odd-length focused two-degree windows
whose captures agree with the manifest center and radius. Regression coverage
includes both the older three-frame window and this 11-frame window:

```sh
python3 tests/test_mcr06_picker_sweep_validation.py
```

### Visibility timeline and navigation exclusion

The Micro initial-course timeline captured at runner seconds 106, 109, 112,
115, and 117. The vehicle ROI changed by zero pixels across these frames; the
viewport changes were confined to the HUD/start-light region. This is no
visible movement in the sampled frames, not proof about input or visibility
causation. The attempted desert sequence `20261102T210729Z-1174687` remained
on the main menu and found no renderer; it is excluded from the vehicle and
visibility conclusions. The probe records a requested label as an attempted
selection until the screenshot confirms the UI.

The full v26 pipeline remains 104/104 `PASS` across all 14 required viewer
stages. Original-image references remain `NOT_COMPARED`, and course visibility
remains `NOT_APPLIED` in the viewer matrix. PR #8 stays Draft; `linux` remains
skipped under the current `main` Draft policy.

### Runtime picker angle calibration (2026-11-02)

The focused picker sampler takes a Micro warm-up capture at 36 seconds and
starts a 100-Hz poll of the live row/angle words before the 38-second scored
capture. In run `20261102T223148Z-1193581`, the nearest Micro angle sample was
3.294 ms before screenshot file mtime. Rows 1–7 use run
`20261102T215945Z-1185759`. This is near-time memory sampling, not frame
presentation synchronization. The latest eight-row runtime run matched each
visible row to the live row field, matched all sampled textures to variant 8,
and exactly matched the selected source face-selector/group prefixes.

The viewer-only angle-offset option is for interactive picker comparison; it
is rejected for batch validation and capture. Reproduce a Micro comparison
with the warmed screenshot and same exact input angle as follows:

```sh
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 0 8 \
  analysis/raw/mcr06-picker-calibration-row0-direct \
  --focus-center 218 --focus-radius 2
bash analysis/scripts/capture_mcr06_picker_angle_sweep.sh 0 8 \
  analysis/raw/mcr06-picker-calibration-row0-minus16 \
  --focus-center 218 --focus-radius 2 --native-picker-angle-offset -16
python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label Micro \
  --original-image analysis/raw/runtime-traces/mcr03/followup/20261102T223148Z-1193581/picker-38s.png \
  --candidate 8=analysis/raw/mcr06-picker-calibration-row0-direct \
  --pose-angle 218 --yaw-radius 0 --fit-variant 8 \
  --output analysis/raw/mcr06-picker-calibration-row0-direct-score.json
python3 analysis/scripts/score_mcr06_picker_single_fit.py \
  --label Micro \
  --original-image analysis/raw/runtime-traces/mcr03/followup/20261102T223148Z-1193581/picker-38s.png \
  --candidate 8=analysis/raw/mcr06-picker-calibration-row0-minus16 \
  --pose-angle 218 --yaw-radius 0 --fit-variant 8 \
  --output analysis/raw/mcr06-picker-calibration-row0-minus16-score.json
```

The eight-row combined metrics report is
`analysis/raw/mcr06-picker-angle-calibration-runtime-rows0-7.json`. Mean
normalized shape IoU rises from `0.671853` to `0.754637` and all eight rows
improve; mean scale-preserving centered IoU rises from `0.664835` to
`0.745196`. This is silhouette evidence only. The 104-resource batch remains
at its zero-offset default. A separately rerun default validation report
records 104/104 visible with zero failures.

The owner manually confirmed Arrow Up accelerates forward once the race has
started. Run `20261102T221713Z-1190248` saw 74 green-lamp pixels followed by
two dark captures 11.27 seconds later, then held Up for ten seconds. Its
130-second screenshot shows the race clock at `00:21:38`; the car ROI is
pixel-identical to the 106-second baseline at all six later sample times.
The ROI report is saved in the ignored run directory. The focus and XTEST
logs show the automated event path, not game-side receipt. Keep the user
observation verified and the automation path unresolved. Current development
build and CTest passed 20/20, including
`mcr06-canonical-appearance-validation`. A direct CLI check confirmed that a
nonzero calibration offset is rejected in batch mode.

## Runtime movement and active-race appearance follow-up (2026-11-03)

The earlier gated X11 XTEST hold produced no car-ROI change and remains a
valid negative result for that input path. A separate Wine Win32 `SendInput`
path now sends Up as extended scan code `0x48/E0`, only after green start
lamps, two dark frames, and an advancing HUD clock. The matched row-4
Transporter run reaches LAP 1 while its same-course no-input control remains
at LAP 0; the row-0 Micro run reaches LAP 7 while its control remains at LAP 0.
Both runs preserve the exact DAT 2 grid and match the selected renderer to
variant 8. Full commands and raw hashes remain in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-correlate-runtime-picker-row-transporter-renderer-and-gated-motion).

The updated same-second comparator also measures a diagnostic bright-yellow
livery component. Across the Transporter timeline its centroid stays within
1.1 pixels of control while 280,803–288,513 of 307,200 viewport pixels change.
On a matched Micro second-130 pair, a central yellow feature moves 0.27 pixels
while 288,899 viewport pixels change. This supports near-fixed screen position
for vehicle detail in two rows as the race scene changes; it does not identify
the native camera transform or recover a full vehicle silhouette.

Eight active-race renderer samples cover model rows 0–7 at runtime variant 8.
Their source XYZ sequences match DAT geometry after row-specific translations.
Across 12,570 fully covered screenshot pixels, 9,381 are exact RGB888 matches
after the mode-1 RGB565 horizontal resolve, and all are within one channel
level. These are direct game-renderer-to-DirectDraw comparisons using
near-time captures. They do not mark the 104-resource viewer-to-original-image
matrix as compared; that matrix remains `NOT_COMPARED`, and per-resource
course visibility remains `NOT_APPLIED`.

PR #8 remains Draft. The current `main` Draft-PR policy intentionally skips
the public `linux` job; `SKIPPED` is not a build or test pass. Protected remote
validation remains unavailable because no protected asset workflow, runner,
or branch protection is configured.

## 2026-11-03: compare a row-3 map-helper call during motion

The row replay comparator now accepts all eight vehicle rows at their
variant-8 DAT IDs and the three verified course-resource IDs (initial/DAT 0,
desert/DAT 1, and second-next/DAT 2). For a matched moving/no-input pair it
requires the same selected vehicle and course, verifies the pinned runtime
map against its DAT payload, and compares only the pointer-contiguous output
prefix. It does not assign a visual meaning to row codes or convert the raw
projected offsets into a general coordinate unit.

The row-3 Kleinlaster pair uses run directories
`20261103T124920Z-1452863` (gated Up) and `20261103T125342Z-1453946` (no
input). Both select DAT 300 variant 8 on DAT 2 and capture
`FUN_0044c0c0` at runner second 124 after the active-race clock advances. The
moving command first waits for green lamps, two dark captures, and two
advancing clock samples before sending extended Up through Wine `SendInput`.
Reproduce the two captures and output replay with:

```sh
MCR03_TIMEOUT_SECONDS=175 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course second-next \
    --advance-race-start --drive-forward --drive-input-method win32-scancode \
    --select-row 3 --trace-resource-selectors \
    --trace-map-call-entry-during-drive --map-call-entry-drive-after-second 124

MCR03_TIMEOUT_SECONDS=175 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course second-next \
    --advance-race-start --select-row 3 --trace-resource-selectors \
    --trace-map-call-entry --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --moving-run analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863 \
  --no-input-run analysis/raw/runtime-traces/mcr03/followup/20261103T125342Z-1453946 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T124920Z-1452863/map-call-dat2-output-comparison.json
```

For this sample, the moving query has 32 captured rows from 36 replay rows;
all 32 match. The no-input prefix has 26 of 26 rows matching. The call
rectangle stays `[292,216,372,240]`, but the raw X/Y inputs change from
`0xf7c/0x7ce` to `0x16a5/0x5a4`. The control's code-1 intervals replay from
cells `(133,69)` and `(134,69)`; the moving sample intersects only zero-valued
cells. This provides a second model row with movement-associated helper and
projection state, while separate-run timing and unresolved code semantics
remain limitations. The full report and mask measurements are in the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-row-3-helper-output-and-projection-under-gated-motion).
The 104-resource viewer pipeline remains unchanged and its image-parity and
viewer-visibility states remain `NOT_COMPARED` and `NOT_APPLIED`.

For one active-race call, use `--single-run`. Run
`20261103T132217Z-1458735` selected the same row-3 Kleinlaster / DAT 300
variant 8 on the initial course / DAT 0. The race clock advanced before the
sample and no driving key was sent. Its 32 pointer-contiguous helper rows all
match the DAT 0 replay, out of 35 replay-expected rows:

```sh
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_DELAY_SECONDS=130 \
  python3 analysis/scripts/probe_mcr06_race_visibility.py \
    --iso '/run/media/nerver/Asphalt Duell' --course initial \
    --select-row 3 --trace-resource-selectors --trace-map-call-entry \
    --map-call-entry-after-runner-second 124

python3 analysis/scripts/compare_mcr06_map_call_output.py \
  --single-run analysis/raw/runtime-traces/mcr03/followup/20261103T132217Z-1458735 \
  --output analysis/raw/runtime-traces/mcr03/followup/20261103T132217Z-1458735/map-call-dat0-single-output-comparison.json
```

Single-call replay proves only that captured current-call rows match the
selected pinned grid for that sample. The matched `--moving-run` /
`--no-input-run` form additionally requires a gated-input/no-input pair with
the same vehicle and course. Neither form assigns run-code draw semantics or
proves that a resolved RGB565 word caused a root-screen pixel.

## 2026-11-03 update: observe target pixel across Flip and next scene-render call

Run `20261103T134051Z-1461740` passed the isolated-display checks and active
race clock gate for Kleinlaster row 3 on DAT 0; it sent no driving input. At
Flip return, the renderer target word at `(337,204)` is `0xc600`. The next
`FUN_00423c50` scene-render call at VA `0x421880` receives a different target
pointer, where the same coordinate reads `0x52aa`; its root capture still
reads `(197,194,0)` there. Disassembly confirms `0x421880` is a call to
`FUN_00423c50`, not a DirectDraw Lock call.

The trace orders a `BltFast` call after Flip return and before the next
scene-render call. Its source/destination objects, origin, and flags are
recorded in the [stage matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-correction-sample-the-target-at-the-next-scene-render-call).
This DAT 0 trace did not capture the return value or prove which surface
supplied the root pixel. The 104-resource pipeline remains unchanged.

## 2026-11-03 update: replay the started-race desert map call

Run `20261103T134648Z-1462921` passed the private-display and pinned-media
checks. Before the helper capture, the race-start lamps cleared and the HUD
clock changed by 209 and then 293 pixels over 5.05 seconds; no input was sent.
The sample selected row-3 Kleinlaster / DAT 300 variant 8 on desert course
resource 1. Its exact runtime grid SHA-256 is
`362b2a23ee1c85277957c636b0742f14b86e536f8a5db40d8825d13ae63101e1`.
All 32 pointer-contiguous helper rows match the DAT 1 replay; 52 rows are
predicted, and the raw call offsets are `0x1679/0x8d4` for rectangle
`[292,216,372,240]`.

This closes the direct row-3 helper-output replay gap for course resources
DAT 0, DAT 1, and DAT 2. It verifies this sampled runtime selection and output
prefix; it does not assign visual meaning to signed grid values or implement
per-resource visibility in the viewer. See the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-direct-row-3-output-replay-on-desert-course-dat-1).
The ignored three-course original-game capture sheet is
`analysis/raw/runtime-traces/mcr03/followup/20261103T134648Z-1462921/row3-three-course-entry-pixel-comparison.png`
(SHA-256 `5fa37c408078232f30822ae61a010f7e0be0fe02265d3b14ede42a103ddb030f`).


## 2026-11-03 update: successful transfer return and Wine backbuffer metadata

Started-race run `20261103T135931Z-1464649` observes the pinned BltFast call
returning HRESULT 0. At that boundary, the tracked resolve target still reads
`0xc600`; the next scene-render call receives another target pointer whose
pixel reads `0x5acb`. The same run's Wine `+ddraw` trace describes the locked
surface as a 640×480 RGB565 `BACKBUFFER`, with 1280-byte pitch. Post-transfer
and next-call root captures are byte-identical and their marked pixel is
`(197,194,0)`, matching RGB565 `0xc600`; 315 viewport pixels differ from the
post-Flip capture. These observations improve the surface binding and return
status evidence, but do not identify the exact pixel source. See the [stage
matrix](../analysis/evidence/MCR-06-STAGE-MATRIX.md#2026-11-03-sample-successful-bltfast-return-and-the-wine-backbuffer-trace).
The 104-resource pipeline remains unchanged.
