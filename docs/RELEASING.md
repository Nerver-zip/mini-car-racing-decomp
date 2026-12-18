---
title: "Making a release"
summary: "Keys, packages, setup programs, the signed feed and hosting: what the owner runs and what stays offline."
category: guide
status: current
tags:
  - launcher
  - packaging
  - security
---

# Making a release

`mcr_release` (built with the other tools) does the signing and packing. It is
never part of a player download. Formats:
[packages](../formats/LAUNCHER-PACKAGES.md), [feed](../formats/LAUNCHER-FEED.md).

## Once: keys and hosting

Do this on a computer you trust. Nothing here belongs in the repository, in CI
or on the download server except the public files named below.

```sh
mcr_release keygen KEYS/root        # offline; only signs root documents
mcr_release keygen KEYS/feed        # signs every feed
mcr_release root --version 1 --purpose production --days 1095 \
  --root-key KEYS/root.pub --feed-key KEYS/feed.pub \
  --sign KEYS/root --out root-1.json
```

Back up `KEYS/root` in two offline places. Losing it means that installed
launchers can never accept new keys. `root-1.json` is public and goes into
every launcher build. Choose an HTTPS folder that serves static files without
a login, such as a public release bucket or a public repository's pages. The
source repository is private and cannot serve it.

## Every release

1. Set the versions. They are SemVer, independent of each other, and never
   reused: `MCR_GAME_VERSION` and `MCR_LAUNCHER_VERSION`.
2. Build both systems from a clean commit:

   ```sh
   export MCR_GAME_VERSION=0.3.0 MCR_LAUNCHER_VERSION=0.2.0
   export MCR_UPDATE_URL=https://downloads.example.org/mini-car-racing/
   export MCR_TRUST_ROOT_FILE=$PWD/private/root-1.json
   packaging/package-linux.sh && packaging/package-windows.sh
   ```

   Without the last two variables the result installs and plays but has no
   update service, and says so. Packaging refuses a fixture root.
3. List every release that should stay available in `releases.json`:

   ```json
   {"releases": [
     {"package": "game-0.3.0-linux-x86_64.zip", "channel": "stable",
      "date": "2027-01-15", "notes": "What changed, in a few sentences."}
   ]}
   ```

   `"revoked": "reason"` withdraws a version: it is no longer offered, and
   players who use it see the reason. The package stays listed.
4. Sign and check:

   ```sh
   mcr_release feed --releases releases.json --channel stable --version 12 \
     --days 90 --sign KEYS/feed --out site
   mcr_release feed --releases releases.json --channel experimental --version 12 \
     --days 90 --sign KEYS/feed --out site
   mcr_release verify --root root-1.json site
   ```

   `--version` must grow with every publication. An experimental release first
   appears with `"channel": "experimental"`; change that to `stable` to promote
   the same artifact.
5. Upload `packages/` first and the channel files last. Publish the setup
   programs with their SHA-256.

Sign a new feed before the old one expires, even without a new version.

## Changing keys

Make the new keys, then a root with the next version, signed by the old **and**
the new root key, and publish it as `root/2.json`:

```sh
mcr_release root --version 2 --purpose production --days 1095 \
  --root-key KEYS/root2.pub --feed-key KEYS/feed2.pub \
  --sign KEYS/root --sign KEYS/root2 --out site/root/2.json
```

Keep every published root in place, since launchers walk the chain. Then sign
the next feed with the new key. This is also the answer to a stolen feed key.

## Changing the save layout

Raise `profile_schema` in `include/mcr/app/build_info.hpp` only when an older
game could damage the new file. Older versions then refuse it, and the launcher
offers the backups.
