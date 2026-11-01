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
must configure a GitHub environment named `original-asset-validation` with
required reviewers and a dedicated self-hosted Linux runner carrying labels
`linux` and `mcr-private-assets`.

Mount the canonical files read-only outside the runner checkout at:

```text
/srv/mcr-private-assets/AsphaltDuell.exe
/srv/mcr-private-assets/datfile.dat
```

The runner needs the project build dependencies, SDL3, OpenGL/Mesa, Xvfb,
Python 3, CMake, and Ninja. The job checks both canonical hashes and verifies
that the files are not writable before configuring `MCR_DAT_ASSET` to the
external DAT path. It runs the normal dev CTest suite, including the
104-resource OpenGL validation. The report is held in a temporary directory,
only per-stage counts are printed, and no proprietary artifact is uploaded.
There are no asset credentials in the job.

The workflow has not been exercised on GitHub yet; environment approval,
runner provisioning, read-only mounts, and the protected job result remain
maintainer setup requirements. A skipped protected test is not a 104-resource
pass.

## Local canonical-asset run

With the canonical DAT at the repository's ignored default path:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure -R mcr06-canonical-appearance-validation
```

The test hashes the DAT, runs `mcr_vehicle_viewer --validate-all` under Xvfb
and software OpenGL, parses schema version 3, and checks the exact 8 × 13
model/variant matrix plus each stage field. It requires the geometry, texture
decode, UV application, selector binding, textured draw, GPU draw, and visible
geometry stages to pass for all 104 resources. These are viewer pipeline
stages, not appearance-compatibility passes. The native draw wrapper chooses
textured versus flat rendering from a processed face-color word; the viewer's
use of a non-`255` face selector as a texture layer remains an interpretation
until confirmed against original pixels. Wheel assembly remains `unverified`,
and the batch report records no automated reference comparison. The validator
also requires those unresolved statuses to stay `unverified` and
`not_compared`. The report records inferred RGB565 masks and lighting, plus
the unresolved quad interpolation difference.

For a persistent local report, run the viewer directly and keep its output in
ignored `analysis/raw/`:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-vehicle-appearance-validation.json
```

The renderer previews indexed textures on vehicle faces using the traced UV
address formula and 32-level palette ramp. Selector binding, RGB565 masks, and
face lighting remain inferred. A qualitative review of all 104 native
captures identified model row 6, variant 8 (DAT ID 326) as the closest visible
candidate for the yellow checkerboard picker car, but the picker screenshot
does not reveal its model/variant index, and no matched-angle or pixel
comparison was run. Wheel placement and exact quad scan conversion also remain
open. To capture all 104 native previews locally, run:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-stage-matrix.json \
  --capture-all analysis/raw/mcr06-all-previews
```

All screenshots remain under ignored `analysis/raw/`. See the
[evidence report](../analysis/evidence/mcr-06-vehicle-appearance.md) for the
static trace and current parity limits.
