---
title: "Experimental League: package and records"
summary: "Files of the experimental-league asset package and of its pictures in high definition, the fields of league.json, the bits this port adds to a course, and the file with the best times."
category: specification
status: current
tags:
  - experimental-league
  - formats
  - assets
---

# Experimental League: package and records

An [asset package](ASSET-PACKAGES.md) with the name `experimental-league`, layout 1.
Reasons: [ADR-0010](../docs/decisions/0010-EXPERIMENTAL-LEAGUE.md).
Written by `tools/track_studio`, read by `src/app/experimental_league.cpp`.
Tests: `experimental-league`, `league-extensions`.

| File | Contents |
| --- | --- |
| `manifest.json`, `LICENSE.txt` | As in every package. |
| `league.json` | Names, texts, laps and routes, below. |
| `ID.course` | One course in the [original's format](ASPHALT-DUELL-COURSE-WORLD.md), not compressed or wrapped. |
| `ID.rgb565` | The preview: 1024x512 pixels, RGB565, little endian, rows from the top. |

## league.json

```json
{"name": "Off the Road", "series": [{"name": "Off the Road", "tracks": [
  {"id": "saltwind", "name": "Saltwind Causeway", "note": "Harbour islands - Easy",
   "about": ["Up to five lines of text."], "laps": 1,
   "route": [[0.61, 0.72], [0.60, 0.72]],
   "seams": [[0, 0, 1, 0, 3, -5.8, 5.8, -3]]}]}]}
```

- A series is a heading in the game's list with the tracks below it. There may be one or several, of any
  size but not empty. The league has at most 30 tracks, and the list must fit in two columns of 19 rows,
  headings included. The studio writes one series.
- `id`: small letters, digits and hyphens, at most 32, unique. It is permanent, because
  the records use it. It also names the two files.
- Text is printable ASCII: `name` up to 24 characters, `note` up to 48, a line of `about` up to 64.
- `route`: the way of the race on the preview from (0, 0) to (1, 1), for the moving light.
- `seams`, optional: x and y of two points, a height, and a move. A car that crosses from
  the right of the first-to-second line to its left, within 0.8 of the height, is moved. No
  track uses one now.

## In high definition

A second [asset package](ASSET-PACKAGES.md), `experimental-league-hd`, layout 1, holds the ground of the
tracks at twice the size: one `ID.art` for each track, and `LICENSE.txt`. The game takes the
newest complete version. It works with any version of the first package, because each file says which
course it was made for.

An `.art` file is what the game also keeps enhanced artwork in ([`art_file.hpp`](../include/mcr/hd/art_file.hpp)).
Numbers are little endian.

| Part | Contents |
| --- | --- |
| 8 bytes | `MCRART1` and a line feed |
| `u32` resource | 1001: a course that is not from the archive |
| `u32` scale | 2 |
| 32 bytes | SHA-256 of the `ID.course` file |
| `u32` length, text | `studio-1`, how the pictures were made |
| `u32` count | One entry for each page of `CourseArt::pages()`, in that order |
| 36 bytes an entry | `u32` format, width, height, levels and CRC-32, `u64` offset and size |
| `u32` | CRC-32 of everything before it |

The format is 5, JPEG: baseline, 1056x1056 pixels, which is a page of 512 game pixels with a margin of 8 on
each side. `levels` is 3, the smaller sizes that the game makes for the texture. Where the course has no
picture, a page continues as the game continues the small one. A file for another course, or
with another number of pages, is not used, and the track shows its normal picture. The same
happens to a single page that is damaged. Test: `hd-art-file`, `track-studio`.

## Errors in a package

A package with an error is not used. The game reports it in its log and tries the
next older one.

## Additions to a course

Bits 2 to 5 of a face's flags hold a surface. Bits 0 (rough ground) and 1 (barrier)
keep their meaning. An unknown number is plain road.

| Number | Surface | Throttle | Side grip | Drag |
| --- | --- | --- | --- | --- |
| 0 | the course's own | | | |
| 1 | ice | 0.7 | 0.3 | 0.7 |
| 2 | mud | 0.9 | 0.65 | 3.5 |
| 3 | grip | 1 | 1.6 | 1 |

## ExperimentalLeague.json

In the folder of the driver profile, written only after a new best time:

```json
{"schema": 1, "records": {"saltwind": {"ticks": 2694, "driver": [80, 108, 97]}}}
```

`ticks` counts 1/120 s. `driver` holds the bytes of the name as in the profile. Records of tracks
that the league does not have are kept. A damaged file or one with another `schema` is
left alone, and new times last until the game ends.
