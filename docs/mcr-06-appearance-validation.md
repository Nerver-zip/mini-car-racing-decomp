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
and software OpenGL, parses schema version 2, and checks the exact 8 × 13
model/variant matrix plus every required status field. It does not promote
`unverified` or `not_compared` to passing states. The current draw mode is
still diagnostic face colors with a separate texture atlas, so successful GPU
draw and visible-geometry stages are not texture fidelity.

For a persistent local report, run the viewer directly and keep its output in
ignored `analysis/raw/`:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-vehicle-appearance-validation.json
```

Texture application to vehicle faces, verified UV mapping, wheel assembly,
and original-game comparison remain open stages. See the
[evidence report](../analysis/evidence/mcr-06-vehicle-appearance.md).
