# MCR-06 appearance validation

## Public CI

The existing public `ci.yml` remains asset-free. It builds the native viewer
and graphics-free core, runs synthetic decoder/material tests, and performs a
synthetic OpenGL smoke draw. Optional local-asset CTest cases return skip code
77 when the canonical DAT is absent. No public workflow downloads the game or
receives asset credentials.

## Protected canonical-asset workflow

`.github/workflows/mcr06-protected-assets.yml` is manually dispatched and
runs only when the selected ref is `main`. Before using it, the maintainer
must publish the workflow on `main`, configure branch protection and a GitHub
environment named `original-asset-validation` with required reviewers, and
register a dedicated self-hosted Linux runner carrying labels `linux` and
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
suite, including the 104-resource OpenGL validation. The report is held in a temporary directory,
only per-stage counts are printed, and no proprietary artifact is uploaded.
There are no asset credentials in the job.

The workflow has not been exercised on GitHub. It exists on the MCR-06 feature
branch but is not present on `main`; GitHub currently lists only the public
`CI` workflow there. GitHub reports zero environments, zero self-hosted
runners, and no branch protection for `main`. The current PR remains Draft.
Updated `main` intentionally skips public CI for Draft PRs, so the PR's
`linux` check is `SKIPPED` by design. This is expected Draft behavior, not a
failure or a validation result. Publish and configure the protected workflow,
environment, runner, read-only mounts, and branch protection before treating
a remote protected job as available. No skipped or absent check is a
104-resource pass.

## Local canonical-asset run

With the canonical DAT and EXE at their ignored default paths:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure -R mcr06-canonical-appearance-validation
```

The test checks the pinned DAT and EXE hashes, runs
`mcr_vehicle_viewer --validate-all` under Xvfb and software OpenGL, parses
schema version 8, and checks the exact 8 × 13 model/variant matrix plus each
stage field. It also requires four generated wheel groups, 64 vertices, and 52
faces per resource, and verifies the executable-owned cap texture, its UVs,
and material binding. The report is bound to the pinned executable hash and
RGB565 masks captured in the isolated Wine run.
Geometry, texture decode, pixel conversion, UV addressing, material binding,
texture application, component-group metadata, wheel geometry, cap UVs, cap
material, GPU draw, and visible geometry pass for all 104 resources in the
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
destination-underlay handling; the OpenGL draw path does not use either helper.
The isolated Wine trace separately records the game selecting 640×480×16 and
the locked backbuffer returning RGB565 masks; the normal vehicle renderer's
live `+0x174` mode remains unobserved. The setup also reads the
mapper's variant argument through the state pointer at `this + 0x16c8` and
index at `this + 0x16cc`; the
captured runtime value is unknown. A separate profile/config setup stores
variant 8 when an active model descriptor's copied byte at `+0x81` is `-1`;
pointer identity with the table used by this picker has not been established.
Its initial angle and projection block are also recovered; exact lighting,
full projection matching, and native quad edge rules remain open. The main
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
bound as a separate material layer. Dynamic steering/spin remain unverified.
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
Reference comparison stays `not_compared` for every resource because the
captures are not matched in camera and scale.
See the [full 104-row stage matrix](../analysis/evidence/mcr-06-stage-matrix.md)
for each model/variant's payload counts and pipeline results.

The latest direct canonical render produced a schema-8 report from run v17 and
104 viewer PPM captures under ignored `analysis/raw/`. Geometry, texture
decode, pixel conversion, UV addressing, material binding, texture application,
component-group metadata, generated wheel geometry, wheel-cap UV mapping,
embedded wheel material, GPU draw, and visible geometry pass for all 104
resources. The optional `--native-picker-camera` mode applies the traced body
transform at its observed initial 90-degree angle. The caller passes transform
flag 1, bypassing the mode-2 half-scale branch, so fitted framing preserves
relative row scales `(2, 1.8, 1)`. Orthographic bounds fitting remains an
approximation of the native screen projection. Reference comparison remains
`not_compared`. To reproduce the run, matrix, catalog, and four-vehicle review:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all --native-picker-camera \
  --dat extracted/asphalt-duell/datfile.dat \
  --exe original/asphalt-duell/AsphaltDuell.exe \
  --report analysis/raw/mcr06-stage-matrix-textured-v17-picker-camera.json \
  --capture-all analysis/raw/mcr06-native-all-variants-v17-picker-camera
python3 analysis/scripts/render_mcr06_stage_matrix.py \
  --report analysis/raw/mcr06-stage-matrix-textured-v17-picker-camera.json \
  --capture-dir analysis/raw/mcr06-native-all-variants-v17-picker-camera \
  --previous-capture-dir analysis/raw/mcr06-native-all-variants-v13 \
  --output analysis/evidence/mcr-06-stage-matrix.md
python3 analysis/scripts/render_mcr06_vehicle_catalog.py \
  --capture-dir analysis/raw/mcr06-native-all-variants-v17-picker-camera \
  --output analysis/raw/mcr06-pr-evidence/vehicle-catalog-104-picker-camera-v17.png
python3 analysis/scripts/render_mcr06_picker_camera_review.py \
  --source-sheet analysis/raw/mcr06-pr-evidence/vehicle-reference-review-wheels-v10.png \
  --capture-dir analysis/raw/mcr06-native-all-variants-v17-picker-camera \
  --output analysis/raw/mcr06-pr-evidence/vehicle-picker-transform-review-v17.png
```

The renderer applies textures using the traced signed selector, descriptor
address mask, UV scales, nearest indexed reads, and 32-level palette ramp. A
review of all 13 viewer variants against cropped original picker thumbnails
finds variant 8 as the strongest visible livery candidate for all four
captures: Micro (model 0 / DAT 274), Kleinwagen (model 1 / DAT 287), Meloreas
(model 6 / DAT 326), and Hengst (model 7 / DAT 339). A separate static
fallback is consistent with this visual result but does not prove the picker
used that table or selected that variant. The traced label table and
selector path map the four captures to rows 0, 1, 6, and 7; the Meloreas and
Hengst labels are corroborated by six and seven logged right-arrow actions.
An exploratory hue-histogram rank against all 13 variants also selects
variant 8 for each of the eight captured rows under all four tested
bin/threshold settings. This ranks color distributions only and does not
establish shape, camera, runtime selection, or image parity; it does not change
the matrix's `not_compared` statuses.
The picker capture does not expose the selected DAT ID or variant value, so
variant 8 remains a visual candidate rather than a confirmed runtime
selection. The angle-90 body transform now comes from the pinned picker setup,
including retained setup rotations, relative row scales `(2, 1.8, 1)`, and the
dynamic z rotation. The caller's flag 1 bypasses the separate flag-0 half-scale
branch in mode 2; fresh call and caller-byte evidence is bundled at
`analysis/raw/evidence-bundles/mcr06/mcr06-picker-projection-calibration-20261102-v3.json`.
The review view's orthographic fit does not reproduce native viewport
projection, lighting, rasterization, or the screenshot's runtime angle. Static
generated wheels render with their embedded cap texture; animation remains
unverified.
Every matrix row therefore keeps `reference_comparison_status` as
`not_compared`. The refreshed v19 eight-row comparison sheet, rows 2–5
all-variant sheet v6, 104-vehicle camera catalog v17, and four-vehicle picker
transform review v17 are attached to the private Draft PR; full-resolution
screenshots and 104 PPM captures remain local and ignored.

The fresh direct v17 batch rendered all 104 resources with zero failures; the
dev suite passed 18/18 and the headless core suite passed 16/16. Schema 8
records four wheel groups, 64 vertices, and 52 faces per resource, plus passing
wheel-cap UV and material stages. The generated stage matrix compares these
captures with v13 and records whether they differ. The unmatched native
projection, light, and raster keep every reference row `not_compared`.
On fetched `main`, PR #8 remains Draft and its public `linux` check is
`SKIPPED` by the updated Draft-PR condition. This is expected policy behavior,
not a pass or failure. GitHub lists only the public CI workflow on `main`; the
protected workflow is present only on the feature branch. GitHub reports no
branch protection, no environment, and zero self-hosted runners, so no remote
protected result is available. The curated visual sheets remain attached to
the private Draft PR. See the
[evidence report](../analysis/evidence/mcr-06-vehicle-appearance.md) for the
static trace and current parity limits.
