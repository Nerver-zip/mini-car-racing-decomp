---
title: "Assets Directory Guide"
summary: "The project's own asset packages, how to change or add one, and the rule that nothing from the original game belongs here."
category: directory-guide
status: current
tags:
  - assets
  - legal
---

# Assets

This tracked directory is only for **original, redistributable** project
resources. Commercial game resources belong in the ignored `original/` or
`extracted/` trees, not here.

Every folder is an [asset package](../formats/ASSET-PACKAGES.md): it has a version of
its own and players download it apart from the game
([why](../docs/decisions/0007-ASSET-PACKAGES.md)).

| Package | Contents |
| --- | --- |
| `championship-tour/` | The Earth with the Moon and eight landscapes, computed by [tools/tour_art](../tools/tour_art/README.md), under the project's MIT license. |

Two packages are not here, because their files are computed and too large for git:
`experimental-league` and `experimental-league-hd`, the tracks of
[Off the Road](../docs/EXPERIMENTAL-LEAGUE.md). [Their manifests](../packaging/computed/README.md) are in the
repository.

## Change a package

1. Change the files, and raise `version` in `manifest.json`. Raise `layout` too if
   released games could not read the new files, and then the number in the game's
   feature list (`include/mcr/app/enhancements.hpp`).
2. Write the list of files again, build and test:

   ```bash
   cmake --build --preset dev
   build/dev/mcr_release refresh assets/championship-tour
   cmake --build --preset dev && ctest --preset dev -R 'assets|tour'
   ```

3. Add a section `assets-NAME-VERSION` to [CHANGELOG.md](../CHANGELOG.md). After the
   merge, [publish it](../docs/RELEASING.md#asset-packages).

## Add a package

Make `assets/NAME/` with the files, `LICENSE.txt` and a `manifest.json` like the one of
`championship-tour` with an empty `files` list. Then follow the steps above. The
build, the setup program and the tests find it by its manifest. The game also needs a
reader for it, and `assets-NAME-1` in its feature list: the setup program contains
exactly the packages that its game reads. For something large, use `optional-assets-NAME-1`: players
then get it when they ask for it.

