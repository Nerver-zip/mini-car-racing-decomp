---
title: "Making a release"
summary: "From a version number to published downloads and a signed update feed: what GitHub Actions does, what the owner runs, and what stays offline."
category: guide
status: current
tags:
  - launcher
  - packaging
  - security
---

# Making a release

GitHub Actions builds the downloads and drafts the release. The owner publishes
it and signs the update feed on their own computer. No workflow ever sees a
private key, so a stolen GitHub login cannot push an update to installed copies.

`mcr_release` does the signing and packing and is never part of a player
download. Formats: [packages](../formats/LAUNCHER-PACKAGES.md),
[feed](../formats/LAUNCHER-FEED.md).

| Step | Who | Result |
| --- | --- | --- |
| Merge the version (and any CHANGELOG.md words) | owner | [CI](CI.md) passes on `main` |
| Push the tag | owner | [release.yml](../.github/workflows/release.yml) builds, checks and drafts the release |
| Publish the draft | owner | The downloads are public |
| Sign and merge the feed | owner | [update-feed.yml](../.github/workflows/update-feed.yml) verifies it and serves it on GitHub Pages |

## Once: keys and hosting

Do this on a computer you trust. Only the `.pub` halves and `root-1.json` may
enter the repository. `KEYS/` in the commands here stands for the folder that
holds the private keys, outside git: for example the ignored
`private/update-keys/`, then `--key private/update-keys/feed`.

```sh
mcr_release keygen KEYS/root        # offline; only signs root documents
mcr_release keygen KEYS/feed        # signs every feed
mcr_release root --version 1 --purpose production --days 1095 \
  --root-key KEYS/root.pub --feed-key KEYS/feed.pub \
  --sign KEYS/root --out packaging/update/root-1.json
```

Back up `KEYS/root` in two offline places. Losing it means that installed
launchers can never accept new keys. `packaging/update/root-1.json` is public
and goes into every launcher build.

In the repository settings, set *Pages > Source* to *GitHub Actions*. The
launcher's builds contain the address
`https://nerver-zip.github.io/mini-car-racing-decomp/`, so renaming the
repository or the account cuts installed launchers off from updates.

## Every release

1. Set `project(... VERSION ...)` in `CMakeLists.txt` and, for words aimed at
   players, add a section to [CHANGELOG.md](../CHANGELOG.md). The game and the
   launcher share the version. Versions are SemVer and never reused. Merge, and
   wait for CI on `main`.

   The release notes are generated
   ([release-notes.py](../packaging/release-notes.py)): the CHANGELOG.md
   section, if any, then *What changed*, every merged pull request and direct
   commit on `main` since the previous release, grouped by Conventional Commit
   type (breaking changes, features, fixes, documentation, tests and tooling)
   and linked. A stable version counts from the previous stable tag, so its
   notes include what its prereleases had. Preview them before tagging:

   ```sh
   packaging/release-notes.py 0.4.0
   ```
2. Tag that commit and push the tag. `v0.4.0-beta.1` makes an experimental
   prerelease of 0.4.0.

   ```sh
   git tag -a v0.4.0 -m "Mini Car Racing 0.4.0" && git push origin v0.4.0
   ```

   The workflow refuses a tag that differs from `CMakeLists.txt`, is not on
   `main`, or whose commit has no passing CI run. If CI is still running on the
   tagged commit, it waits up to 40 minutes. A tag pushed before this wait
   existed, such as `v0.4.0-beta.1`, fails with "CI has not passed" instead:
   once CI passes, rerun it with `gh run rerun <run id>` (`gh run list
   --workflow release.yml` gives the id). To try the build first, start
   *Release* by hand: it publishes nothing.
3. Download the draft's setup program, install it and race once. Then publish
   the draft.
4. Sign the feed and commit the result through a pull request:

   ```sh
   cmake --build --preset core --target mcr_release
   packaging/update-feed.py sign --tool build/core/mcr_release --key KEYS/feed --add 0.4.0
   git add packaging/update
   ```

   Publish the draft first: `sign` stops with "no GitHub release" or "still a
   draft" otherwise. This downloads the published packages, signs both
   channels for 180 days with the next feed version, and checks the result.
   The pull request runs only *Update feed*, which checks the signed files
   against the published packages in about two minutes and deploys nothing; CI
   skips feed-only changes, and a later tag counts the CI result of the last
   commit that changed anything else. Each new entry carries the
   first CHANGELOG.md paragraph (without a section, the generated features and
   fixes, cut near 400 characters), which launchers up to 0.4.0-beta.3 print, and
   the release page,
   `https://github.com/Nerver-zip/mini-car-racing-decomp/releases/tag/vX.Y.Z`,
   as `notes_url`; entries signed earlier gain their page too. After the merge,
   launchers offer the update. From 0.4.0 they print no notes: *What's new* and
   *Release notes* open that page. Older launchers ignore the field.

The game reads [asset packages](../formats/ASSET-PACKAGES.md), and `sign` refuses a
game whose packages are not listed. A new or changed package must therefore be
published first, or added in the same command:

```sh
packaging/update-feed.py sign --tool build/core/mcr_release --key KEYS/feed \
  --add assets-championship-tour-1.0.0 --add 0.4.0
```

To withdraw a version, add `"revoked": "reason"` to its entries in
`packaging/update/releases.json` and sign again without `--add`. It is no longer
offered, and players who use it see the reason. Keep the packages on the
release. To promote an experimental version, change its `channel` to `stable`.

Sign again before the feed expires, even without a new version. A weekly run
fails two weeks before that, and two weeks before the root document expires.
An expired feed stops updates and nothing else.

## Asset packages

A package in `assets/` has its own version and its own release. It does not need a new
game, and the version of the game does not matter.

1. Merge the new files with a raised version ([how](../assets/README.md#change-a-package))
   and a section `assets-NAME-VERSION` in CHANGELOG.md.
2. Tag that commit with the package's name:

   ```sh
   git tag -a assets-championship-tour-1.0.0 -m "Championship Tour 1.0.0"
   git push origin assets-championship-tour-1.0.0
   ```

   [release-assets.yml](../.github/workflows/release-assets.yml) refuses a tag that
   no manifest describes or that is not on `main`, packs the folder and drafts
   a release. The draft does not become the "latest" release, which stays with the game.
3. Publish the draft.
4. Sign the feed with `--add assets-championship-tour-1.0.0` and merge it, as above.

The zip has the same bytes on every computer, so `mcr_release package --component assets
--out FILE assets/championship-tour` shows whether the draft holds what is in the
repository. The game's own release attaches the packages too, but only so that
they can be used with a portable copy: the feed takes them from their own release.

### Computed packages

The packages in [packaging/computed](../packaging/computed/README.md) are too large for git, and their pictures take
hours to compute. So the owner publishes the files that were built and driven, not a second build.

1. Raise the version in `cmake/Tools.cmake`, build the target, play the result, and commit the manifest:

   ```sh
   cmake --build --preset release --target experimental-league-hd
   cp build/release/assets/experimental-league-hd/1.0.0/manifest.json \
     packaging/computed/experimental-league-hd.json
   ```

   Add the section `assets-experimental-league-hd-1.0.0` to CHANGELOG.md, and merge.
2. Tag and push as above. The workflow checks the tag and drafts a release *without* a file.
3. Pack the folder that you played and add it to the draft:

   ```sh
   build/release/mcr_release package --component assets \
     --out assets-experimental-league-hd-1.0.0.zip \
     build/release/assets/experimental-league-hd/1.0.0
   gh release upload assets-experimental-league-hd-1.0.0 assets-experimental-league-hd-1.0.0.zip
   ```

4. Publish the draft, then sign the feed with `--add`. Signing downloads the published file and refuses it
   if it is not what the committed manifest describes.

Keep a package below 512 MB: launchers refuse larger ones, and an entry above that makes them refuse the
whole feed. Publish both packages before a game that names them, because the feed is not signed without them.

## Updates from the previous release

Installed launchers update themselves, so every release must also install
through the previous release's updater. The released programs trust only the
production root and the feed URL compiled into them, so the full check with
the real previous download can only run against the live feed. Do it on the
experimental channel before the stable release:

1. **Locally, before tagging.** Build the previous tag and this source with
   disposable keys and run the update suite. It installs the old release
   with its own setup program, lets the old launcher refuse an altered
   package and recover from a new launcher that cannot start, then updates to
   the candidate and checks saves, the restored feature list, the default
   save choice and offline rollback.

   ```sh
   git worktree add build/mcre-01/v030 v0.3.0
   packaging/make-upgrade-releases.sh build/mcre-01/standalone build/mcre-01/v030 linux windows
   python3 analysis/qa_harness/launcher_e2e.py build/mcre-01/standalone \
     --dat DATFILE.DAT --exe AsphaltDuell.exe --image mcr-desktop:24.04 --display x11 \
     --suite standalone-update --out build/mcre-01/standalone-linux
   python3 analysis/qa_harness/launcher_e2e.py build/mcre-01/standalone \
     --dat DATFILE.DAT --exe AsphaltDuell.exe --image mcr-desktop:wine --windows --display x11 \
     --suite standalone-update --out build/mcre-01/standalone-windows
   ```

   The old launcher here is rebuilt from the tag with test trust, so this
   checks its updater code, not the published bytes. Wine is not Windows.
2. **Experimental channel, with the real download.** Tag `vX.Y.Z-beta.1`,
   publish that prerelease and sign it with `--add X.Y.Z-beta.1`; a version
   with a suffix goes only to the experimental channel. On a test computer or
   account with nothing to lose, install the **published** previous setup
   program, keep a copy of the user folder, choose *Experimental* under
   **Versions** and update. Check that the new version is selected after one
   restart, Classic progress and the original files are unchanged, Enhanced
   opens a fresh separate save until *Share Classic* is chosen, and
   *Versions* can return to the previous release. Do this on native Windows
   and on Linux.
3. **Stable.** Tag `vX.Y.Z` and continue with *Every release*.

Failure cases and what the player keeps:

| Case | Result |
| --- | --- |
| Feed unreachable, expired, altered, older or signed by an unknown key | Nothing is downloaded or switched; the status explains it |
| Package bytes differ from the signed digest | Refused before unpacking; the old version stays active |
| Asset package cannot be downloaded, or the game is open while one is replaced | The whole update stops and can be repeated; the old version stays selected |
| New launcher fails to open | The start program returns to the old launcher and cancels the pending game |
| New game fails before its first picture | The previous game is selected again and the new one is not offered |
| New game needs a newer launcher than the one selected | It stays unavailable, also by hand, until that launcher is active |
| Interrupted download or switch | The old version stays selected; the next start continues |

Release packaging sets each game's minimum launcher to its own version
(release.yml), so a 0.4.0 game is never started by the 0.3.0 launcher,
which would ignore the save choice. To withdraw a broken version, revoke it
(see above); launchers that already switched keep *Versions* to go back.

## Building the downloads locally

```sh
export MCR_UPDATE_URL=https://nerver-zip.github.io/mini-car-racing-decomp/
export MCR_TRUST_ROOT_FILE=$PWD/packaging/update/root-1.json
packaging/package.sh linux && packaging/package.sh windows
```

Without these variables the result installs and plays but has no update service,
and says so. Packaging refuses a fixture root.

## Changing keys

Make the new keys, then a root with the next version, signed by the old **and**
the new root key, and commit it as `packaging/update/root/2.json`:

```sh
mcr_release root --version 2 --purpose production --days 1095 \
  --root-key KEYS/root2.pub --feed-key KEYS/feed2.pub \
  --sign KEYS/root --sign KEYS/root2 --out packaging/update/root/2.json
```

Keep every published root in place, since launchers walk the chain. Then sign
the next feed with the new key. This is also the answer to a stolen feed key.

## Changing the save layout

Raise `profile_schema` in `include/mcr/app/build_info.hpp` only when an older
game could damage the new file. Older versions then refuse it, and the launcher
offers the backups.
