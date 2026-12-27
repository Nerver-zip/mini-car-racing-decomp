---
title: "Asset packages"
summary: "Folder, manifest, versions and layouts of the project's own art, how a game names what it reads, and the files of the Championship Tour package."
category: specification
status: current
tags:
  - assets
  - formats
  - packaging
  - championship-tour
---

# Asset packages

An asset package holds art and data made by this project. It has its own version and
is released apart from the programs. Reasons:
[ADR-0007](../docs/decisions/0007-ASSET-PACKAGES.md). This is not a format
for mods.

Implementation: `src/app/asset_package.cpp` (what a game accepts),
`src/launcher/package.cpp` and `src/launcher/installation.cpp`. Tests:
`asset-package`, `launcher-assets`.

## Where it is

| Place | Folder |
| --- | --- |
| Repository | `assets/NAME/` |
| Installation | `assets/NAME/VERSION/` |
| Portable copy, build folder | `assets/NAME/VERSION/` beside the game |
| Published | `assets-NAME-VERSION.zip`, a zip as in [LAUNCHER-PACKAGES.md](LAUNCHER-PACKAGES.md), on the GitHub release of that name |

A package whose files are computed and too large for git has no folder in the repository.
`packaging/computed/NAME.json` is its manifest, a copy of the published one.

A game inside an installation looks only in that installation. CMake copies the
packages of the repository into the build folder.

## Manifest

```json
{
  "component": "assets",
  "files": [
    {"path": "map.bc1", "sha256": "...", "size": 614400}
  ],
  "format": 1,
  "layout": 1,
  "name": "championship-tour",
  "title": "Championship Tour",
  "version": "1.0.0"
}
```

- `name` has small letters, digits and hyphens. For a feature of the
  [registry](../include/mcr/app/enhancements.hpp) it is the feature's key.
- `version` is SemVer and orders the packages. It is independent of the game's.
- `layout` counts from 1. It grows when a game that reads the old layout could not
  read the new files. New pictures in the same form keep it.
- `title` is what the launcher shows, 1 to 100 bytes.
- There is no `target`: a package holds no programs and is the same for every system.
- `files` lists everything except the manifest. `mcr_release refresh FOLDER`
  writes the list. The path and size limits of program packages apply.

## What a game reads

A game names each package that it reads among the features of `--build-info`, as
`assets-NAME-LAYOUT`, for example `assets-championship-tour-1`. Launchers that do
not know this form keep it like any other unknown feature.

`optional-assets-NAME-LAYOUT` means the same for a package that players only get when they
ask for it. Setup programs leave it out, and a game without it is complete.

The game takes the newest version of that name and layout whose files are all there
with the right size. The manifest's `version` must be the name of the folder. The
game does not compute hashes: the launcher does that when a package arrives and
when the player chooses *Check everything*. If the content turns out to be
unusable, the game tries the next older version, and then goes on without the package.

## In the launcher

- **Offer.** The newest version of the needed name and layout that is not withdrawn. If
  the installed one is withdrawn, the newest good one replaces it, even if it is
  older.
- **Optional.** Offered beside its feature under **Experience** or **Graphics**. Once it is
  installed, newer versions come with other updates.
- **Install.** The zip is verified against the feed, unpacked and checked in a
  private folder and then moved into place. Older versions of the same layout are
  removed afterwards. This needs the game to be closed.
- **Remove.** A package that no installed game reads goes when a game version is
  removed. The player can remove an optional one at any time.
- **Record.** `installation.json` does not mention packages, since launchers before
  0.4.0 refuse a record with another component.

## `championship-tour`, layout 1

The pictures of the [World Tour](../docs/WORLD-TOUR.md). The package keeps the name it was
published under.

| File | Contents |
| --- | --- |
| `map.bc1` | The Earth and the Moon |
| `league-a.bc1` to `league-g.bc1`, `moon.bc1` | The country of each league |
| `places.json` | Where the signs and the way are |
| `LICENSE.txt` | The licence of the package |

A picture is 1280x960 in BC1 without a header: rows of 8-byte blocks, 614,400
bytes.

`places.json` has two members, in pixels of the 640x480 screen:

- `route`: 61 pairs `[x, y]`, the way from League A to G. League *i* is at point
  `10 i`, and the points between are its races.
- `stages`: for each of the eight leagues, five pairs `[x, y]`, the foot of each
  sign.

A place outside the picture or below y = 399, where the buttons are, or another
count, makes the package unusable.
[tools/tour_art](../tools/tour_art/README.md) writes these files.

## `experimental-league` and `experimental-league-hd`, layout 1

The 21 tracks of Off the Road, and their ground at twice the size. Both are optional and
computed. Files: [EXPERIMENTAL-LEAGUE.md](EXPERIMENTAL-LEAGUE.md).
