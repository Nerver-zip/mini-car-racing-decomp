---
title: "CI infrastructure"
summary: "GitHub-hosted CI: Linux distribution matrix, native Windows build and packaged-test runs, desktop packages, cross-platform arithmetic fingerprint check, caches, and validation record."
category: guide
status: current
tags:
  - ci
  - infrastructure
  - build
  - windows
---

# CI infrastructure

This document owns the automatic CI path. The reconstruction, fidelity and
asset rules remain in [AGENTS.md](../AGENTS.md), [WORKFLOW.md](WORKFLOW.md) and
[COMPARISON.md](COMPARISON.md); this page describes where and how the gates
run.

## Scope

- [ci.yml](../.github/workflows/ci.yml) is the automatic CI workflow. It runs
  on GitHub-hosted runners for pushes to `main`, for non-draft pull requests
  and on manual dispatch. Draft pull requests are skipped to save runner
  minutes, so a Draft PR still needs the local gates of
  [AGENTS.md](../AGENTS.md). A change to nothing but the signed feed
  (`packaging/update/stable.json`, `experimental.json`, `releases.json`) skips
  CI: no build reads those files, and *Update feed* checks them instead. A
  change to the root (`root-1.json`, `root/`) still runs CI, because launcher
  builds embed it.
- [release.yml](../.github/workflows/release.yml) builds the player downloads
  for a version tag and drafts the GitHub release, and
  [update-feed.yml](../.github/workflows/update-feed.yml) checks the signed feed
  in pull requests and on `main`, and serves it on GitHub Pages from `main`.
  [release-assets.yml](../.github/workflows/release-assets.yml) drafts the release of
  an asset package for a tag `assets-NAME-VERSION`. [RELEASING.md](RELEASING.md)
  describes all three.
- [mcr06-protected-assets.yml](../.github/workflows/mcr06-protected-assets.yml)
  is a separate, manually dispatched validation path. It needs the canonical
  original files, which must never be uploaded to GitHub, so it stays on its
  dedicated `[self-hosted, linux, mcr-private-assets]` runner and
  `original-asset-validation` environment.
- No workflow downloads, manufactures, commits or publishes Asphalt Duell
  assets. Every CI test is asset-free; asset-dependent tests skip.
- Until 2026-12-17 the automatic workflow ran one Ubuntu 26.04 container job
  on the owner's M910q self-hosted runner. Its history is in
  [HANDOFF-HISTORY.md](HANDOFF-HISTORY.md).

## Stacked pull requests

Only the top of a stack runs CI. The `scope` job looks for an open, non-draft
pull request whose base is this branch. If that one contains this exact commit,
its run covers both, and every job here is skipped. Otherwise, or when GitHub
does not answer, CI runs. To use it:

- Propagate a fix from a lower branch to the ones above, and push them together
  (`git push origin lower middle top`). A lower branch pushed alone runs its own
  CI, because the top does not contain the new commit yet.
- The check happens when a pull request gets an event. If the top is closed or
  returns to draft, start the run of the one below by hand
  (`gh workflow run ci.yml --ref BRANCH`).
- A skipped lower pull request rests on the result of the top one. Read that
  before merging the stack.

## Jobs

| Job | Runner | What it proves |
| --- | --- | --- |
| `scope` | `ubuntu-24.04` | Nothing about the code: decides whether this run is needed ([stacked pull requests](#stacked-pull-requests)). |
| `repository checks` | `ubuntu-24.04` | Documentation metadata and index ([check_docs.py](../analysis/scripts/check_docs.py)); the preservation audit is current (`--check`). |
| `linux (ubuntu-26.04)` | `ubuntu-24.04`, digest-pinned `ubuntu:26.04` container | Full `dev` and `core` configure, build and CTest, including the Xvfb/Mesa renderer tests and the [seeded Versus regression](#seeded-versus-regression). |
| `linux (fedora-43)` | `ubuntu-24.04`, digest-pinned `fedora:43` container | The same on a second distribution: another GCC, glibc, SDL3 and Mesa build. |
| `windows (MSYS2 MinGW-w64, native)` | `windows-2025` | Native Windows build of the full `dev` preset with the MSYS2 UCRT64 toolchain and SDL3, and the CTest suite run on Windows. |
| `packages` | `ubuntu-24.04` | The recipe of the [release](RELEASING.md), shared through [build-packages](../.github/actions/build-packages/action.yml): builds the pinned Docker toolchain images, both setup programs with their update packages ([package.sh](../packaging/package.sh) checks their contents and libraries) and the Windows test bundle; runs the Linux game's `--version` on Ubuntu 24.04, Debian 13 and Fedora 43 containers; uploads everything with `SHA256SUMS`. |
| `windows (packaged tests, native)` | `windows-2025`, once with `powershell` 5.1 and once with `pwsh` 7 | Unzips the Windows test bundle built by `packages` and runs its `run-tests.ps1`: the cross-compiled release toolchain's test executables run on native Windows. |
| `cross-platform arithmetic fingerprint` | `ubuntu-24.04` | Collects the arithmetic fingerprint and CPU model of all eight x86-64 results above and fails unless they are all equal, whatever the vendor. Runs after failed jobs too; skipped only with the whole run, as on draft or covered pull requests. |

The last check compares the fingerprint that LAN admission uses
([LAN-PORTABILITY.md](../analysis/evidence/LAN-PORTABILITY.md)). The
`deterministic-math`, `extended` and `lan-rollback` tests in every job already
require fixed values, including the digest of four short races; the table
shows on which processors that happened. GitHub assigns Intel or AMD runners
at random, so a run can consist of one vendor only: read the table before
citing it for both. The check does not replace the
cross-build replay equality or the certification suite, which need
private captures and stay local.

The launcher's decisions, formats, signatures and HTTP client are tested in
every `dev` leg (`ctest -R launcher`), and `core` runs all of them that need no
window or network. Installing needs the player's original files, so CI cannot
do it: [the packaged checks](QA-HARNESS.md#packaged-launcher-checks) are local.

The hosted Windows runner has no GPU and no display for the player, so CI
does not launch the game or a LAN race on Windows; those remain manual steps
in [MCR-18-DESKTOP-REPORT.md](MCR-18-DESKTOP-REPORT.md#remaining-gaps).

## Reproduce a job locally

Linux legs use the same dependency script as CI:

```sh
docker run --rm -v "$PWD:/src" -w /src fedora:43 sh -c '
  .github/scripts/install-linux-deps.sh fedora &&
  git config --global --add safe.directory /src &&
  cmake --preset dev && cmake --build --preset dev && ctest --preset dev &&
  cmake --preset core && cmake --build --preset core && ctest --preset core'
```

Use `ubuntu:26.04` with `debian` for the other leg. Run it in a clean clone:
the container writes `build/` as root.

The `packages` job runs `packaging/package.sh windows dist` and
`packaging/package.sh linux dist`, then:

```sh
packaging/in-container.sh mcr-mingw:24.04 sh -c \
  'cmake --preset windows-core && cmake --build --preset windows-core'
python3 packaging/package-windows-tests.py --build build/windows-core --out dist
```

On Windows, MSYS2 UCRT64 with the packages listed in `ci.yml` builds with
`cmake --preset dev`, `cmake --build --preset dev` and `ctest --preset dev`.
The Windows build does not register four Linux-host tooling tests
(`docs-validator-unit`, `qa-harness-unit`, `inventory-audit-check`,
`state-oracle-synthetic`): they rely on POSIX paths, shebang stubs or a
skip-free POSIX run, and they run in the Linux legs. `lan-processes` does
run on Windows, with native Winsock peers. The job used
MINGW64 until 2026-12-23, when MSYS2 stopped offering NumPy there. Pillow is not
installed, so `fun-smoke-controlled-input` skips there and runs in the Linux
legs.

## Seeded Versus regression

The **Check seeded Versus CPU commands and respawn** step runs immediately
after the dev build in each Linux job. Reproduce it locally with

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

## Dependencies and pinning

- Container images are pinned by digest in `ci.yml`. Distribution packages
  are the current archive versions; every job prints the installed versions
  (`install-linux-deps.sh`, `pacman -Q` on Windows). Investigate a
  regression from those logs before changing a pin.
- The `packages` job builds the images of `packaging/docker/`, which fetch
  SDL3 at the tag in the Dockerfile; the revision lands in each
  package's `BUILD-INFO.txt`. The images are cached in the GitHub Actions
  cache (`type=gha`) per Dockerfile.
- `install-linux-deps.sh` fails if `ccache`, `glxinfo` or `xvfb-run` is
  missing, because CMake would otherwise silently drop the renderer tests.
- Actions are the GitHub-maintained `actions/*`, `docker/*` and
  `msys2/setup-msys2`, at major-version tags that run on Node 24.

## Caches

Every job that compiles uses ccache: both Linux legs, the MSYS2 Windows
job and the `packages` job. The other jobs compile nothing. Each keeps a
ccache directory in the workspace, restored with `actions/cache` under a
per-platform key (`ccache-<platform>-<sha>`, falling back to the newest
entry for that platform; the `packages` key also hashes the Dockerfiles).
`CCACHE_COMPILERCHECK=content` invalidates entries when the compiler
changes, and `CCACHE_BASEDIR` makes paths relative so hits survive a new
workspace. Build trees are never cached: each job configures fresh. The
final `ccache --show-stats` step is a diagnostic, not a gate.

The package builds run in the Docker images, which include ccache.
[in-container.sh](../packaging/in-container.sh) enables it only when
`MCR_CCACHE_DIR` is set, as CI does; local package builds keep ccache off.
A warm cache does not change the packages: on 2026-12-17 a Linux package
built through ccache (178 of 178 hits on the second build) had the same
executable and library bytes as one built without it.

The Docker toolchain images themselves are cached as build layers
(`type=gha`), so SDL3 is rebuilt only when a Dockerfile changes.

## Security

- `permissions: contents: read` at workflow level. Only two jobs get more: the
  `draft` job of a version tag may create a release and attest its files, and the
  `deploy` job may publish to Pages. Neither checks out or runs repository code.
  There is no `pull_request_target` workflow, and no workflow holds a signing key.
- Release builds compile everything: they do not restore the compiler cache.
- Hosted runners are discarded after each job, so pull requests from forks
  cannot persist state on the owner's hardware. Fork workflow approval stays
  a repository setting.
- Tests set `SDL_AUDIO_DRIVER=dummy` and run without an audio server.

## Validation record

See the [MCR-18 desktop report](MCR-18-DESKTOP-REPORT.md#continuous-integration)
for the first runs of this workflow and what they established.

## Maintenance

- Do not add `continue-on-error`, test filters or a persisted build
  directory to make a failing gate pass.
- When a pinned image changes, update the digest here and in `ci.yml`,
  reproduce the leg locally, and run `actionlint`.
- A skipped fingerprint check compared nothing. Once an input job ran, the
  check runs and fails on a missing result, even when later jobs were skipped
  because an earlier one failed.
- The fingerprint check expects eight results. Adding or removing an x86-64
  job changes that count in the `cross-platform` job.
- The packaged-test bundle needs CTest to list each test's command. CTest
  drops the command when it cannot find the configured emulator, so the
  CI build of `windows-core` clears `CMAKE_CROSSCOMPILING_EMULATOR`; the
  bundler fails when it would bundle nothing.
