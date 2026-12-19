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
| Merge the version and its notes | owner | [CI](CI.md) passes on `main` |
| Push the tag | owner | [release.yml](../.github/workflows/release.yml) builds, checks and drafts the release |
| Publish the draft | owner | The downloads are public |
| Sign and merge the feed | owner | [update-feed.yml](../.github/workflows/update-feed.yml) verifies it and serves it on GitHub Pages |

## Once: keys and hosting

Do this on a computer you trust. Only the `.pub` halves and `root-1.json` may
enter the repository.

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

## Going public with 0.3.0

Everything below is prepared; the repository is still private. `root-1.json` is
in place, and its private keys are in the ignored `private/update-keys/` of the
owner's checkout. Delete this section afterwards.

1. Copy `private/update-keys/root` to two offline places, check both copies,
   then delete it from the computer. Keep `feed`.
2. Make the repository public, then let outside contributors run workflows only
   after approval, and turn on Pages:

   ```sh
   R=Nerver-zip/mini-car-racing-decomp
   gh repo edit $R --visibility public --accept-visibility-change-consequences
   gh api -X PUT repos/$R/actions/permissions/fork-pr-contributor-approval \
     -f approval_policy=all_external_contributors
   gh api -X POST repos/$R/pages -f build_type=workflow
   ```

3. Open the README in a private browser window. The trailer and the pictures
   were uploaded while the repository was private; if one is missing, upload it
   again and replace its address.
4. Continue with step 2 of the next section for `v0.3.0`. Tag it only now:
   GitHub attests where the files were built for public repositories only.

## Every release

1. Set `project(... VERSION ...)` in `CMakeLists.txt` and add a section to
   [CHANGELOG.md](../CHANGELOG.md). The section becomes the release notes and
   its first paragraph the text in the launcher. The game and the launcher share
   the version. Versions are SemVer and never reused. Merge, and wait for CI on
   `main`.
2. Tag that commit and push the tag. `v0.4.0-beta.1` makes an experimental
   prerelease of 0.4.0.

   ```sh
   git tag -a v0.4.0 -m "Mini Car Racing 0.4.0" && git push origin v0.4.0
   ```

   The workflow refuses a tag that differs from `CMakeLists.txt`, is not on
   `main`, or whose commit has no passing CI run. To try the build first, start
   *Release* by hand: it publishes nothing.
3. Download the draft's setup program, install it and race once. Then publish
   the draft.
4. Sign the feed and commit the result through a pull request:

   ```sh
   cmake --build --preset core --target mcr_release
   packaging/update-feed.py sign --tool build/core/mcr_release --key KEYS/feed --add 0.4.0
   git add packaging/update
   ```

   This downloads the published packages, signs both channels for 180 days with
   the next feed version, and checks the result. After the merge, launchers offer
   the update.

To withdraw a version, add `"revoked": "reason"` to its entries in
`packaging/update/releases.json` and sign again without `--add`. It is no longer
offered, and players who use it see the reason. Keep the packages on the
release. To promote an experimental version, change its `channel` to `stable`.

Sign again before the feed expires, even without a new version. A weekly run
fails two weeks before that, and two weeks before the root document expires.
An expired feed stops updates and nothing else.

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
