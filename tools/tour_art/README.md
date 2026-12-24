---
title: "Championship Tour scenery"
summary: "How the map and the eight league pictures of the Championship Tour are computed, how to change and rebuild them, and their licence."
category: directory-guide
status: current
tags:
  - championship-tour
  - assets
  - tools
---

# Championship Tour scenery

`tour_art` computes the nine pictures behind the
[Championship Tour](../../docs/CHAMPIONSHIP-TOUR.md) screens and the table of
the places that the game puts its signs on.

**Provenance.** Everything comes from the formulas in this folder: noise for the
ground, curves for roads and coasts, a sun and a sky. The program reads no picture, no
font and no file of the original game, and no image model was used. The result is
under the project's [MIT license](../../LICENSE).

What the league pictures show was chosen by looking at the original's 40 stages:
which country each one is in, its colors, and what stands there. The models in
`landmarks.inc` were written by hand after that and hold no data of the original.

## Files

| File | Contents |
| --- | --- |
| `tour_art.cpp` | Noise, terrain, road, trees, water, sky, renderer and BC1 packing. |
| `globe.inc` | The Earth and the Moon: coasts, climates, clouds, craters and the places of the leagues. |
| `landmarks.inc` | Bridges, buildings, ships and palms as distance functions. |
| `scenes.inc` | The league pictures: the country of each stage and its sights. |
| [`assets/championship-tour/`](../../assets/championship-tour) | The [asset package](../../formats/ASSET-PACKAGES.md) with the packed pictures and `places.json`, the way over the Earth and the places of the signs, printed by `--places`. |

A picture is 1280x960 in BC1, 614,400 bytes. The Enhanced renderer uses it as it
is when enhanced textures are on. All other cases use a 640x480 copy in 16-bit
color, like the original's pictures.

## Rebuild

```bash
cmake --build build/release --target mcr_tour_art
T=build/release/mcr_tour_art
for scene in map league-a league-b league-c league-d league-e league-f league-g moon; do
  $T $scene /tmp/$scene.ppm
  $T --pack assets/championship-tour/$scene.bc1 /tmp/$scene.ppm
done
$T --places > assets/championship-tour/places.json
```

Then raise the version of the package and refresh its list of files, as in
[assets/README.md](../../assets/README.md#change-a-package).

For a quick look at a change:

```bash
$T league-c /tmp/draft.ppm 640 480 1
```

## The road stays clear

Nothing may stand on the road, hide it from the camera or throw a shadow on it. The
land and the trees keep to this by themselves: they are cut where they would reach
into the line of sight. Buildings are placed by hand, so check them:

```bash
$T --check            # all leagues, about 20 seconds
$T --check league-c   # one of them
```

It looks at 7,500 places on each road, names every model that hides or shades one, and
then fails. Bridges and the ribs are excepted, since the road leads through them.

Build with optimization. Another compiler may round differently, so a rebuilt
picture can differ in single pixels. After moving a stage, the Earth or a camera, always
rebuild the pictures and `places.json` together. The `championship-tour-screens`
test fails if two signs overlap, but only a look at the screen shows whether a sign
stands at its stage.

## Changing a league

All leagues share one camera and one circuit: three stages in front, two behind.

1. Edit the stage in `sights()` in `scenes.inc`. Places are pixels from the middle of
   its part of the picture. For what the road crosses, the first number is the
   distance along the road. A lake with `true` also runs as a river below the bridge.
2. Run `--check`, render a draft, and see that nothing stands below the sign.
3. Rebuild, run the test, and look at the screen in the game: signs, plates and
   the row of buttons cover parts of the picture.
