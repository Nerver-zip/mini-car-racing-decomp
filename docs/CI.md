---
title: "CI infrastructure"
summary: "Automatic M910q self-hosted CI: runner contract, digest-pinned Ubuntu 26.04 job container, build/graphics/Python dependencies, ccache, security gates, resource limits, and migration validation."
category: guide
status: current
tags:
  - ci
  - infrastructure
  - self-hosted
  - build
---

# CI infrastructure

This document owns the automatic CI path. The reconstruction, fidelity and
asset rules remain in [AGENTS.md](../AGENTS.md), [WORKFLOW.md](WORKFLOW.md) and
[COMPARISON.md](COMPARISON.md); this page describes where and how the existing
gates run.

## Scope

- [ci.yml](../.github/workflows/ci.yml) is the ordinary automatic CI workflow.
  It runs for pushes to `main` and for non-draft, same-repository pull requests.
- [mcr06-protected-assets.yml](../.github/workflows/mcr06-protected-assets.yml)
  is an independent, manually dispatched validation path. It remains on its
  dedicated `[self-hosted, linux, mcr-private-assets]` runner and
  `original-asset-validation` environment. The generic M910q runner does not
  satisfy those labels, and this migration does not redirect or relax the
  protected path.
- No workflow downloads, manufactures, commits or publishes Asphalt Duell
  assets.

## Seeded Versus regression

The **Check seeded Versus CPU commands and respawn** step runs immediately
after the dev build in the existing Linux job. Reproduce it locally with

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_versus_seed_regression_tests
ctest --preset dev --no-tests=error -R '^versus-seed-regression$' --output-on-failure
```

The [fixture](../tests/versus/versus_seed_regression_test.cpp) checks profile order
and the gameplay RNG state immediately before the first pickup. It runs
seven autonomous controllers through the countdown and launch on a flat
synthetic course for Easy seed 10000 and Hard seed 25743. The first
route-dependent turn is outside this check. A separate prepared fatal hit
checks the four-tick command latch, respawn deadline and kill credit. A
failure names the seed, tick and participant. An absent test also fails.

Both full CTest presets include this asset-free case. The [original race
comparisons](QA-HARNESS.md#same-seed-versus-comparisons) need private
captures and the pinned DAT. A skipped comparison contributes no evidence.
The workflow's draft and repository gates apply to the entire job.

## Runner contract

Automatic CI targets the repository-scoped runner:

```text
[self-hosted, Linux, X64, m910q]
```

The M910q infrastructure, not the workflow, owns the following controls:

- CPU affinity restricted to cores `0-1`.
- The global cross-repository mutex that allows one active CI job.
- The shared Docker-in-Docker daemon and persistent Docker volumes.
- Runner registration, labels and repository access.

The workflow submits exactly one job, with no matrix and no parallel jobs. It
uses at most two parallel compile processes (`--parallel 2`,
`CMAKE_BUILD_PARALLEL_LEVEL=2`) and keeps CTest serial. The `concurrency` block
only cancels superseded runs of the same ref inside this repository; it is not
a substitute for the cross-repository mutex.

The workflow makes no host changes. Its only persistent state is the
Docker-managed ccache volume described below.

## Job container and dependencies

The job runs in a digest-pinned Ubuntu 26.04 container:

```text
ubuntu:26.04@sha256:d66b366dac61b575bee2aef07e9c26e8070096fbe84a3d4d3eb0da069b5d76db
```

This matches the previous hosted `ubuntu-26.04` operating system and avoids
depending on the M910q host image, which is not assumed to be Ubuntu. A
prebuilt CI image would remove install time, but would need a separate registry,
publication and bootstrap path before the first pull request. The pinned base
plus one apt transaction keeps this migration self-contained and
reversible. The dependency install runs once before checkout because the base
image has no `git`; the same package set then serves both the `dev` and `core`
configurations.

The job installs current Ubuntu archive versions of the following packages:

| Package | Purpose |
| --- | --- |
| `build-essential` | C++20 compiler and libc headers |
| `cmake` | Presets and build system (minimum 3.21) |
| `ninja-build` | Preset generator |
| `ccache` | Compiler launcher cache |
| `libsdl3-dev` | SDL3 development files |
| `libgl-dev` | OpenGL development files |
| `libgl1-mesa-dri` | Mesa software rasterizer (llvmpipe/swrast) |
| `libglx-mesa0` | Mesa GLX vendor library |
| `mesa-utils` | `glxinfo` diagnostic |
| `xvfb` | Virtual X server and `xvfb-run` |
| `xserver-xorg-core` | Xorg server/GLX modules |
| `xauth` | `xvfb-run` authorization |
| `python3` | CTest Python tests and documentation checks |
| `python3-pil` | Pillow for the headless input/asset helpers |

Package versions can change with Ubuntu archive updates; the exact installed
versions are recorded in every job log. This avoids failures when an old
package version is removed, at the cost of a changing dependency set.

The install precedes the checkout. Without `git` in the base image the
workspace cannot be populated. The version-recording step also asserts that
`ccache`, `glxinfo` and `xvfb-run` are present. This is intentional: CMake warns
and omits the headless renderer tests when `xvfb-run` is missing, so a later
stage must not silently lose that coverage.

Checkout is a shell `git fetch`, not a JavaScript action. The first
self-hosted run (2026-11-20) showed why: the DinD runner mounted `/__e`
read-only, but the runner's Node 24 runtime was not present at
`/__e/node24/bin/node`, so `actions/checkout@v4` could not start. The shell
checkout fetches `+${GITHUB_REF}` (the pull-request merge ref or `main`),
resets and cleans the workspace, checks out `FETCH_HEAD`, verifies that
`HEAD == GITHUB_SHA`, and authenticates with an ephemeral
`http.extraheader`. It also marks the runner-owned workspace as a Git safe
directory, because the container runs as root while the workspace is mounted
from the host. No JavaScript action remains in the workflow.

Headless graphics remain software-rendered. The container has no host display
socket, no GPU requirement and no Wine dependency. Tests registered by CMake
use `xvfb-run` with `LIBGL_ALWAYS_SOFTWARE=1`; the explicit diagnostic step runs
`glxinfo -B` under the same Xvfb configuration.

## Gates and commands

Both full presets still run. The additional seeded check runs before the
graphics diagnostics so a CPU failure is easy to find in the job log.

| Gate | Hosted workflow | Migrated workflow |
| --- | --- | --- |
| Checkout | `actions/checkout@v4` | Shell `git fetch` of the exact `GITHUB_REF`, `HEAD == GITHUB_SHA` verified |
| Dependency install and version log | One apt step; versions logged | One apt step before checkout; versions and tool paths logged |
| `dev` configure | `cmake --preset dev` | Same preset plus `CMAKE_CXX_COMPILER_LAUNCHER=ccache` |
| `dev` build | `cmake --build --preset dev --parallel 2` | Unchanged |
| [Seeded Versus regression](#seeded-versus-regression) | None | `ctest --preset dev --no-tests=error -R '^versus-seed-regression$' --output-on-failure` |
| Headless OpenGL | `xvfb-run ... glxinfo -B` | Same command wrapped in a 300-second timeout |
| `dev` tests | `ctest --preset dev` | Unchanged |
| `core` configure/build/test | `cmake --preset core`, build, `ctest --preset core` | Same presets plus the CXX ccache launcher flag |
| ccache report | None | `ccache --show-stats` after the gates (diagnostic only) |

Only the standalone regression uses `-R`. The full dev and core runs are
unfiltered and retain `outputOnFailure: true`. The protected-asset workflow
is unchanged.

Draft pull requests are skipped by the same condition as before. The condition
additionally requires `github.event.pull_request.head.repo.full_name` to equal
this repository, so external fork pull requests never reach the self-hosted
runner. Pushes are limited to `main`; there is no `pull_request_target`
workflow and no write token. The shell checkout sends the read-only token in an
ephemeral `http.extraheader` and stores only the public repository URL in
`.git/config`.

## ccache

The project enables only C++, so CMake is configured with:

```text
-DCMAKE_CXX_COMPILER_LAUNCHER=ccache
```

A C launcher can be added if the project starts building C sources.

The cache lives in the Docker named volume
`mcr-mini-car-racing-decomp-ccache`, mounted at `/ccache`, so it survives job
containers and checkout cleanups. The job sets:

| Variable | Value | Reason |
| --- | --- | --- |
| `CCACHE_DIR` | `/ccache` | Persistent volume |
| `CCACHE_COMPILERCHECK` | `content` | Invalidate when the compiler binary changes |
| `CCACHE_MAXSIZE` | `2G` | Bound cache growth on the shared host |

The base directory is written to the cache configuration from the container's
`$GITHUB_WORKSPACE` after checkout (`ccache --set-config=base_dir=...`). The
`${{ github.workspace }}` context can still report the runner's host path in a
container job, so it is not used for the cache path.

Ccache hashes the compiler, command line, preprocessed source and headers, so a
cache hit cannot substitute incompatible source or flags. Build directories are
not persisted or reused: every job configures fresh, and a cache miss simply
recompiles. The Debug `-g` build can include the working directory in the cache
key, so the `dev` and `core` trees may keep separate entries; the main expected
benefit is fewer recompilations of unchanged translation units across repeated
runs of the same preset. The first run is cold and gets no speedup. The first
successful self-hosted run measured 146 cacheable calls, 0 hits, 146 misses and
1.38% of the 2 GB cap. The final `ccache --show-stats` output records hits,
misses and cache size; it is a diagnostic, not a quality gate.

To clear the cache safely on the M910q host, with no CI job running:

```sh
docker volume rm mcr-mini-car-racing-decomp-ccache
```

The volume is recreated by the next job. Do not delete build trees during a job
and do not add a persisted CMake build directory; ccache is the only compiler
cache.

## Resource and timeout bounds

The M910q has four CPU cores and approximately 16 GB of RAM. CI is restricted
to cores `0-1` and is globally serialized. Inside that envelope this workflow
uses two compile processes, serial CTest, one job and a 60-minute job timeout.
There is no matrix, no service container and no GPU/display dependency. The
ccache cap is 2 GB. The job timeout bounds a stuck Xvfb/Mesa process and
prevents it from holding the cross-repository mutex indefinitely.

## Migration validation

This change is CI infrastructure only. The repository owner explicitly
authorized skipping a repeated full local `dev`/`core` build and CTest run for
this task; the general validation rule in [AGENTS.md](../AGENTS.md) is not
weakened and still applies to code changes.

Static and focused checks performed on 2026-11-20:

- `actionlint` 1.7.12 with `shellcheck` 0.11.0 on both workflow files: no
  findings. `.github/actionlint.yaml` declares the `m910q` custom label.
- YAML parse of both workflow files.
- `bash -n` and `shellcheck` 0.11.0 on all ten `run` blocks in `ci.yml`: no
  findings.
- A disposable `ubuntu:26.04@sha256:d66b...` container resolved every pinned
  package and reported CMake 4.2.3, ccache 4.12.3, Ninja 1.13.2 and Pillow
  12.1.1.
- The same disposable container ran `glxinfo -B` under
  `xvfb-run` with `LIBGL_ALWAYS_SOFTWARE=1` and reported Mesa llvmpipe
  (LLVM 21.1.8), OpenGL 4.5 core/compatibility.
- A minimal CMake/Ninja C++ probe using `CMAKE_CXX_COMPILER_LAUNCHER=ccache`
  and `ccache --set-config=base_dir=...` produced a warm-rebuild hit
  (1 hit / 1 miss across two builds), confirming the launcher wiring. This
  is a hello-world probe, not a project build.
- The shell checkout was exercised against `refs/heads/main` and
  `refs/pull/15/merge`, both on the host and in a root container with a
  host-owned workspace: the fetched `HEAD` matched the expected commit, an
  untracked file was removed on reuse, the safe-directory handling worked, and
  `.git/config` contained only the public repository URL.
- Configure-only checks for both `dev` and `core` succeeded in the pinned
  image with the ccache launcher, and the `dev` test registration included
  `native-renderer-smoke`, `native-renderer-ghosting` and
  `native-track-renderer-texture-smoke`. No build or CTest execution was
  performed.
- `python3 analysis/scripts/check_docs.py` for this documentation change.

The first ready PR run (2026-11-20) failed before checkout: the DinD container
received a read-only `/__e` mount without `/__e/node24/bin/node`, so
`actions/checkout@v4` could not start. The shell checkout removed that
JavaScript-action dependency. Its first run then exposed Git's
dubious-ownership check on the runner-owned workspace, so the step now adds
`safe.directory` before init. Both fixes were tested locally in a root
container with a host-owned workspace.

The following ready run
([44786897879](https://github.com/Nerver-zip/mini-car-racing-decomp/actions/runs/44786897879))
passed in 3m 32s: checkout, dependency installation, `dev` configure/build,
headless `glxinfo`, `ctest --preset dev` (47 tests, 0 failed, 8 skipped),
`core` configure/build/test (43 tests, 0 failed, 7 skipped) and the ccache
report all succeeded. The skipped tests are the existing asset/local-capture
and QA integration gates; no new skip was added. Ccache was cold on this first
successful run: 146/146 misses, 1.38% of the 2 GB cap. Later runs should show
the expected warm-cache hits.

The owner-approved exception covers repeated local full `dev`/`core` builds
and CTest suites; the self-hosted run above now provides that remote execution
record. Curated graphical regression comparisons, asset validation and Wine
runs remain out of scope. A failed or skipped check is not evidence that the
migration works; the successful run and its logs are the evidence here.

## Untested assumptions and remaining validation

- The 2026-11-20 run exercised job-container creation, the Docker Hub image
  pull, Ubuntu archive access, the ccache volume, checkout, configure, build,
  CTest and headless GL successfully. Repeat-run stability and warm-cache hits
  remain to be observed.
- Ubuntu package versions can change between runs; investigate regressions
  using the versions recorded in the job log.
- The shell checkout's `git` HTTP authentication and refspec work against this
  repository. The fetch/checkout sequence was exercised locally against
  `refs/heads/main` and a pull-request merge ref, and remotely on the run above.
- The runner service is pinned to cores `0-1` by infrastructure; the workflow
  only limits its own parallelism. The run log showed the `[m910q mutex]` slot
  being released after the job, consistent with the external serialization.
- Headless Xvfb/Mesa startup is confirmed by the passing renderer tests. One
  earlier local probe stalled with the test shell as PID 1; that did not recur
  remotely.
- Warm ccache hits are expected but not yet measured. The first successful run
  was cold (146/146 misses); a later run should show hits in the stats step.
- Repository settings for fork pull requests (approval policy and runner-group
  access) are not encoded in the workflow. The workflow's same-repository gate
  is defense in depth; keep the runner accessible only to this repository and
  keep fork workflows disabled or approval-gated.
- No required-check or branch-protection configuration was changed. The job id
  and check name remain `linux`.

## Maintenance

When updating the Ubuntu image or investigating dependency regressions:

1. Inspect the package versions recorded by the job.
2. In a disposable container, verify installation and the headless graphics checks.
3. Update the image digest or package list as needed, then run `actionlint` and
   the focused container check.
4. Do not add `continue-on-error`, test filters or a persisted build directory
   to make a failing gate pass.

The workflow intentionally keeps the existing job id `linux` to preserve the
current check context and uses no JavaScript actions. If a JavaScript action is
added later, the job container must provide a usable `/__e/node24` runtime or
the runner must mount valid externals; otherwise the action cannot start under
the DinD setup.
