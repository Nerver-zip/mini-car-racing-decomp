---
title: "Night circuits with dynamic lighting"
summary: "Recipe, limits, known traps and checks for Track Studio night circuits that use the Enhanced dynamic lighting."
category: guide
status: current
tags:
  - tracks
  - lighting
  - track-studio
  - audit
---

# Night circuits with dynamic lighting

How to light a night circuit so that it works with the dynamic lighting and
without it. Settings, file formats and the renderer are in
[DYNAMIC-LIGHTING.md](../../../../docs/DYNAMIC-LIGHTING.md). The worked example
is [night.cpp](../../../../tools/classic/night.cpp), circuits `classic06` to
`classic10`. They are built with `mcr_classic`, which takes the same commands
as `mcr_track_studio`.

## The one rule

A night circuit is seen in two ways, and both must be drivable:

- **With dynamic lighting** (Enhanced, with its `.lighting.json` and `.gbuf`):
  headlights, brake lights, live beacons, dimmed moonlit ground.
- **Without it** (`--no-lighting`, or the files are missing): only what was
  baked. There are no headlights, so a circuit baked for headlights is far too
  dark here.

So bake the ground bright enough to drive, and let the renderer dim it.

## Recipe

1. **Choose the mood that the lighting shows**, then bake a brighter one:

   ```cpp
   constexpr float moon = 3.F, camera = 1.25F;
   sun(s, 36.F, 34.F, mood.sun_color * moon, mood.zenith * moon,
       mood.horizon * moon, .020F);
   s.exposure = mood.exposure * camera;
   s.bloom_from = mood.bloom_from * camera;
   s.dynamic_lighting.enabled = true;
   s.dynamic_lighting.ground_exposure = 1.F / (moon * camera);
   ```

2. **Keep unlit ground dark enough to be dimmed.** Baked pixels below about
   grey 59 (of 255) are dimmed fully, above 186 not at all. That keeps lamp
   pools, windows and signs bright. Pale ground under a bright moon falls in
   between and stays too light.
3. **Leave dark stretches on purpose.** Headlights need something to do. The
   five circuits space their lamps `2.35-2.75` units apart and leave whole
   bends, underpasses and one shortcut unlit. Keep lamps at the start, at forks
   and merges, and on viaducts.
4. **Do not hide a decision in the dark.** Headlights reach `4.9-6.3` units,
   and a boosted car drives that in about a second. Light jumps, landings and
   hazards, or put them after a lit stretch.
5. **Let the exporter handle normal lamps.** Every light in `scene.lights` is
   baked into the ground and exported for cars only. Do not add it to
   `dynamic_lighting.extra` as well.
6. **Split a pulsing lamp** with a helper like `beacon()`: bake the steady part
   and make only the pulse live. If both parts are complete, the lamp lights
   its place twice.
7. **Give wet ground its gloss in the material** (`look.mirror`). It goes into
   the `.gbuf`, and headlights shimmer on it. Keep gravel and grass matte.

## Limits to design around

| Limit | What to do |
| --- | --- |
| Spotlights and car explosions cast shadows. Any other live **point** light, such as a beacon, shines through walls and decks. Shots and hits shine through walls, but not down through their road | Place live beacons away from walls. Near a crossing set `layer` to `0` (road below) or `1` (deck) |
| A wall thinner than `0.12` units, or far from the lamp, can leak light. The step holds up to 1.9, 2.4 and 2.9 units (low, medium, high) | Make walls that must stop a beam at least `0.12` thick |
| A pole, a wire or an open rail covers the ground behind it in the height map, so a beam throws a jagged shadow as wide as a wall | Set `thin = true` on its material (`slim()` in `tools/elements/site.cpp`). Do the same for a start arch over a road that climbs |
| A bank or a prop that hides the lower road in the picture also hides it in the height map, and the beam of a car that leaves an underpass ends there | Begin the deck early, so that no bank stands in front of the lower road, and keep props `0.3` off the near wall |
| Lava lies below its walls, so its own glow never reaches the road beside it | Put its lights `0.4` to `1.5` above the surface, higher for a wide lake, but below the deck where a bridge crosses (`glow_from` in `tools/elements/site.cpp`) |
| A solid more than `0.62` units above a beam counts as a bridge, and light passes | Do not rely on a tall building to shade the road behind it |
| 24, 40 or 64 lights at once. Each car uses four, and car lights go first. A fight adds up to 4, 8 or 12, and they go before beacons as well | On low and medium quality a full grid can push live beacons out. Bake every light that drivers need |
| Below a bridge the surface map knows only the deck. The renderer guesses the road there and keeps the bank below it dark | Look at the gaps between piers while a car passes under the bridge |
| Cars cast no light shadows on each other | Nothing to do |
| The renderer damps the grain of level ground only. On a climb of `.25` and more, the bumps of an asphalt material turn into blotches in a headlight | Fade the bumps out with the slope, as `pave_roads` in `tools/elements/site.cpp` does, and look at a beam on every climb |
| A `.gbuf` takes 11-32 MB per circuit | Count it when you plan a package |

## Checks

Iterate with one sample. It takes about two minutes for a large circuit and
writes all the files. Use the normal sample count for the final build.

```sh
build/release/mcr_classic build classic08 out/night 1
```

The build must print `dynamic lighting exported (N lights, ...)`. Check that
every beacon you placed is in the file. A landmark without room is skipped
without a message, and its beacon with it:

```sh
python3 -c 'import json,sys
for l in json.load(open(sys.argv[1]))["lights"]:
    if l.get("pulse_hz"): print(l["tag"], l["position"])' out/night/classic08.lighting.json
```

**Brightness without the lighting.** Measure the overview. The five circuits
have a mean between 22 and 48. A version with means of 9 to 22 was too dark:

```sh
magick out/night/classic08.ppm -colorspace Gray -format '%[fx:mean*255]\n' info:
```

**Race pictures.** Take the same tick with the lighting and with
`--no-lighting`, on a private display without sound or gamepads:

```sh
look() { # look OUT.ppm TICK viewer arguments...
  local out=$1 tick=$2; shift 2
  env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER \
    SDL_AUDIO_DRIVER=dummy SDL_JOYSTICK_HIDAPI=0 \
    SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x1209/0x4d43 \
    PULSE_SERVER=/nonexistent PIPEWIRE_REMOTE=/nonexistent \
    MCR_AUDIO=0 MCR_QA_AUTOPILOT=1 MCR_QA_RENDER_ONLY_CAPTURE_TICKS=1 \
    timeout 170 xvfb-run -a -s '-screen 0 1280x720x24' \
    build/release/mcr_race_viewer --dat extracted/asphalt-duell/datfile.dat \
    --size 1280 720 --graphics native,wide,filter --drive --no-audio \
    --drive-capture-at "$tick" "$out" --review-stop-ticks $((tick + 2)) "$@"
}
look out/night/on.ppm 600 --track-id classic08 --course-file out/night/classic08.course --versus-cpu 3
look out/night/off.ppm 600 --track-id classic08 --course-file out/night/classic08.course --versus-cpu 3 --no-lighting
```

The first run must print `dynamic_lighting=on ... gbuf=studio`. A
`dynamic_lighting=off reason=...` line means that a file was refused, and
another `gbuf` value that the surface file was not found.

Look at the pictures at full size, at `--lighting-quality low` too:

- the start grid with every car's lamps, a dark bend, and a wall beside a beam;
- each bridge from above and from below, and each beacon at two moments;
- the darkest place of the lap in the picture without the lighting.

Last, run the CPU race of
[track-quality-audit](../../track-quality-audit/SKILL.md) Stage F.

## Changing the renderer

These mistakes were made once. Each has a test now, or a reason in the code.

| Mistake | Rule |
| --- | --- |
| Lamps placed from the car's bounding box floated 7 to 13 pixels off the paint | A lamp is where a ray meets the body mesh, drawn with the projection of the body (`car_point()`), not of the race camera |
| Shadow rays had a fixed number of steps, so low quality leaked through walls | Keep the length of a step fixed and let the quality limit the distance |
| Normals of wreck pieces did not turn with the piece | Rotate normals with everything that moves on its own |
| The player's own explosion lit nothing when other cars raced | Test an effect for the player and for an opponent, alone and in a race. `MCR_QA_LIGHT_LOG=1` shows which effects light the view |
| Rock below a road lit up white while cars passed under a bridge | A ray that the map cannot follow needs another reason to be let through. Test the place behind it, too |
| A race with CPU cars crashed at its end, only with the NVIDIA driver | Free everything that owns graphics memory before the context. Mesa hides this mistake, so try a real card |
| A failed setup was logged as off but stayed half on | Read and check everything first, and switch the lighting on last |
| A sidecar could name any file on the computer | Accept only a relative path without `..`, drive or share |
| Low lamps turned fine road grain into deep folds | Weaken the bump detail of level ground |
| A lit Time Trial ghost vanished in the dark or looked like an opponent | The ghost takes no light and has no lamps. Keep it so |

Classic mode, daytime courses and `--no-lighting` must stay byte-identical to
the branch before the change. Compare the same tick of `A1` in both modes.
