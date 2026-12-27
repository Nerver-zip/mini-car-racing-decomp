---
title: "Computed asset packages"
summary: "The manifests of the asset packages whose files are too large for git: what they hold, how to make one again, and what checks the published copy."
category: directory-guide
status: current
tags:
  - assets
  - packaging
---

# Computed asset packages

The files of these packages come from code in this repository and are too large for git. Each
`NAME.json` is the `manifest.json` of the version to publish, with the size and SHA-256 of
every file. [Why](../../docs/decisions/0007-ASSET-PACKAGES.md#later-optional-and-computed-packages).

| Manifest | Build target | Contents |
| --- | --- | --- |
| `experimental-league.json` | `experimental-league` | The 21 tracks of [Off the Road](../../docs/EXPERIMENTAL-LEAGUE.md) |
| `experimental-league-hd.json` | `experimental-league-hd` | Their ground in high definition |

`update-feed.py sign` refuses a published package that differs from its manifest here.
[Publish one](../../docs/RELEASING.md#computed-packages).
