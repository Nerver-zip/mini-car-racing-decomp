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

The workflow has not been exercised on GitHub. `gh api` currently reports no
self-hosted runners, and this manual workflow is restricted to `main`; the
current MCR-06 PR remains Draft. Provision the environment, runner, and
read-only mounts before treating a remote protected job as available. Updated
`main` intentionally skips public CI for Draft PRs, so the PR's `linux` check
is skipped. A skipped protected or public check is not a 104-resource pass.

## Local canonical-asset run

With the canonical DAT at the repository's ignored default path:

```sh
cmake --preset dev
cmake --build --preset dev --parallel 4
ctest --preset dev --output-on-failure -R mcr06-canonical-appearance-validation
```

The test checks the pinned DAT hash, runs `mcr_vehicle_viewer --validate-all`
under Xvfb and software OpenGL, parses schema version 4, and checks the exact
8 × 13 model/variant matrix plus each stage field. It also binds the report to
the pinned executable hash and RGB565 masks captured in the isolated Wine run.
Geometry, texture decode, pixel conversion, UV addressing, material binding,
texture application, GPU draw, and visible geometry pass for all 104 resources
in the local canonical run. These are viewer pipeline stages, not appearance-
compatibility passes. The signed selector and texture-descriptor binding are
traced through the projected-face consumer; camera/light inputs and exact
native quad edge rules remain open. Wheel assembly stays `unverified`, and
reference comparison stays `not_compared` for every resource because the
captures are not matched in camera and scale.

The latest direct canonical render produced a schema-4 report and all 104
native captures under ignored `analysis/raw/`. To reproduce it, run:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-stage-matrix-textured-v4.json \
  --capture-all analysis/raw/mcr06-native-all-variants-v4
```

The renderer applies textures using the traced signed selector, descriptor
address mask, UV scales, nearest indexed reads, and 32-level palette ramp. The
original picker captures map `Micro` to model 0 / DAT 266 and `Kleinwagen` to
model 1 / DAT 279. Side-by-side review shows body and presentation mismatches;
the native previews have no assembled wheels. Later captures show `Meloreas`
after six right-arrow steps and `Hengst` after seven. Their row 6 and row 7
associations remain inferred from the step count and lookup order. The
yellow/black livery of `Meloreas` resembles model 6, variant 8 / DAT 326, but
its native body is taller and boxier. Model 7, variant 8 / DAT 339 has a closer
low-profile silhouette and racing livery to `Hengst`; the missing wheels and
unmatched camera still prevent an identity claim. These are candidates, not
matches. The matrix keeps `reference_comparison_status` as `not_compared`.
Curated visual sheets are attached to the private Draft PR as qualitative
evidence; full-resolution screenshots and 104 PPM captures remain local and
ignored.

The local validation completed `ctest --preset dev --output-on-failure` with
18/18 passing, including the canonical 104-resource test. The protected GitHub
workflow remains unrun because its self-hosted runner is not provisioned. To
capture all 104 native previews locally, run:

```sh
LIBGL_ALWAYS_SOFTWARE=1 SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip \
  xvfb-run -a -s "-screen 0 800x600x24 +extension GLX +render -noreset" \
  build/dev/mcr_vehicle_viewer --validate-all \
  --report analysis/raw/mcr06-stage-matrix-textured-v4.json \
  --capture-all analysis/raw/mcr06-native-all-variants-v4
```

The full-resolution captures remain under ignored `analysis/raw/`; only the
two curated qualitative sheets are attached to the private PR. See the
[evidence report](../analysis/evidence/mcr-06-vehicle-appearance.md) for the
static trace and current parity limits.
