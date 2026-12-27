---
title: "ADR-0007: The project's own assets are released apart from the game"
summary: "Why new art comes in packages with their own versions instead of inside the game program, how they reach players without breaking released launchers, and what was left out."
category: decision
status: current
tags:
  - assets
  - packaging
  - launcher
  - architecture
---

# ADR-0007: The project's own assets are released apart from the game

New art that this project makes is an **asset package**: a zip with its own version,
offered in the signed update feed next to the game and the launcher. The first
one holds the pictures of the [Championship Tour](0006-CHAMPIONSHIP-TOUR.md).
Format: [ASSET-PACKAGES.md](../../formats/ASSET-PACKAGES.md).

## Context

Until now the project had no art of its own. Everything on the screen came from
the player's copy of the original, and the programs held only code.

The first version of the Tour put its nine pictures into the game program. For
one feature that is the simplest way: one file to ship, no path to look for, nothing
that can be missing or of the wrong version. The price is paid later:

- The pictures made up 5.5 of the program's 15 MB, and everyone got them, also those
  who only play Classic.
- Every game update downloads them again, although they did not change.
- A better picture needs a new game release, for every system.
- It does not grow. The owner plans new maps, cars and skins.

The owner asked for the separation before the first release of the Tour. It is
cheapest now: no released game has pictures inside, so nothing has to be moved.

## Decision

1. **A package is a folder in this repository**, `assets/NAME/`, with a
   `manifest.json` that lists every file with its hash. The published zip is made
   from it, the same bytes for every system.
2. **Packages have their own versions.** New pictures are a new package, not
   a new game.
3. **The game says what it can read.** Among its features it names the package and a
   `layout` number, for example `assets-championship-tour-1`. The layout grows only
   when older games could no longer read the files. Two games on one computer can
   read different layouts of the same package.
4. **The launcher keeps packages.** It downloads, verifies, updates, repairs and
   removes them like program versions. They are in `assets/NAME/VERSION/` of the
   installation, outside the versions of the game that use them.
5. **What belongs together stays together.** The places of the Tour's signs are in the
   package, beside the pictures that they point at.
6. **A missing package is never an error of the game.** The game starts, the
   original modes work, and the feature that needs the package says so.
7. **The setup program contains the packages that its game reads**, so that a
   first installation works without internet.

## Released launchers

Launchers up to 0.4.0-beta.3 refuse a whole feed when one release in it has an
unknown component. They would never update again. For that reason packages have a list
of their own in the feed, `assets`, which these launchers ignore. The released reader was
run on such a feed and accepts it.

The same launchers refuse an `installation.json` with an unknown component, so
packages are not recorded there. A complete folder is the record: its manifest
is checked against the files each time.

A player who comes from such a launcher gets the new launcher and the new game
first. The new launcher then offers the package.

## Later: optional and computed packages

The tracks of [Off the Road](0010-EXPERIMENTAL-LEAGUE.md) did not fit two of the rules above.

- **Optional.** They are far larger than the game, and most of a player's time is spent elsewhere. A game
  names such a package `optional-assets-NAME-LAYOUT`. The launcher offers it where its feature is
  switched on, downloads it when asked, keeps it up to date once it is there, and can remove
  it. The setup program does not contain it. Launchers that do not know the longer name
  treat it like any unknown feature: they do not offer it, and nothing else changes.
- **Computed.** The files come from code in this repository and are too large for git. The repository
  holds the package's manifest instead, `packaging/computed/NAME.json`, with the hash of each
  file. The owner builds and uploads the zip; `update-feed.py sign` refuses one with other files.
- **Served by GitHub Releases.** The feed names the address of the release's own file. The
  site of the feed has room for 1 GB in all, and every launcher since 0.3.0 accepts such an address.

## Considered and not chosen

- **Keep the pictures in the program** and separate later. It works for the Tour
  alone, but later there would be players to move over.
- **Put them into the game's package as loose files.** Smaller program, but the same
  downloads and the same release for every picture.
- **Download them from the game.** The game has no network code for the internet
  and no keys. Trust stays in one program.
- **One package for all art.** Every new skin would download every map again.
- **A mod format.** A package is made by this project and signed with its key.
  What players make themselves needs other rules, and the
  [mod format](../../mods/README.md) is still open.

## Consequences

- Before a game that reads a new package or layout is offered, the package must be
  published. `update-feed.py sign` refuses to sign otherwise.
- `assets/` is a published interface: changed files need a new version and
  `mcr_release refresh`. The test `launcher-assets` fails if the list is out of
  date.
- New kinds of content need a reader in the game first. A package brings files, not
  behavior. There is no field for the kind of content yet, since only one reader exists.
- What the packages hold must be the project's own work. Nothing from the original
  may get into them, and nothing without a clear licence.
