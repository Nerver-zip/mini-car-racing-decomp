---
title: "MCRE-02 HD proof of concept"
summary: "Experiment: one Time Trial race drawn natively in 1920x1080 with locally enhanced original art. Results, measurements, failures and a recommendation. Not a supported feature."
category: tracking
status: current
tags:
  - enhanced
  - rendering
  - textures
  - report
---

# MCRE-02 HD proof of concept

**Experimental. Not for merge.** One race (course 0, Streetcruiser, Time Trial)
can be driven in five presentations that switch live. The question was how good
the game can look, not how to ship it.

**Recommendation: go ahead with a dedicated Enhanced graphics milestone**, in
two steps: native rendering first, enhanced textures as an optional pack.

## Try it

Linux x86-64, a GPU with OpenGL 3.3 and BC7 textures, and Vulkan for the
generation step. The original game data must already be set up as for any race.

This report describes the experiment as the owner validated it. Its tools and
viewer keys are not on the branch any more: the game's own generator and features
replaced them, see the [production plan](MCRE-02-PLAN.md). To run them again,
check out the commit of the experiment, `5df64a8` (local tag `mcre-02-poc`).

```sh
tools/hd_poc/run.sh setup       # build, fetch the upscaler (checksums pinned), Python venv
tools/hd_poc/run.sh generate    # make the texture packs, about 5 minutes for `original mix`
tools/hd_poc/run.sh play        # drive in mode D, full screen (FULLSCREEN= for a window)
tools/hd_poc/run.sh demo        # the same with an autopilot
tools/hd_poc/run.sh compare     # every mode at the same tick, as PNG files
```

| Key | Action |
| --- | --- |
| F1 | A: baseline, 640x480 and original textures, the existing renderer |
| F2 | B: native 16:9 at window resolution, original textures |
| F3 | C: 640x480, enhanced textures |
| F4 | D: native 16:9, enhanced textures |
| F5 | E: native 4:3, enhanced textures |
| Tab | Flip between the last two modes |
| F9, F10, F11 | Split screen between the last two modes, move the divider |
| F6 | Next texture pack |
| F7, F8 | Filter for original textures; course edge continued or black |
| F12, F, P | Screenshot of every mode, full screen, autopilot |

Without `MCR_HD_PACKS` in the environment none of this code runs.

## Answers

1. **How much better can it look?** A lot. Lines, kerbs, rails and the car change
   from noisy steps to clean shapes, and the view is 33% wider
   (853 instead of 640 game pixels). It still looks like the same game.
2. **What does native rendering give?** Nearly all of the improvement of the car.
   Its original textures hold far more detail than 640x480 can show. It also
   gives smooth rotation, sub-pixel scrolling, soft occlusion edges and the wide
   view. The course itself stays jagged, because the jagged lines are in the art.
3. **What do enhanced textures give?** Nearly all of the improvement of the
   course, and little for the car. They already help at 640x480 (mode C), where
   the 4x art acts as antialiasing. That was unexpected.
4. **Which algorithms work best?** A mix: `realesr-animevideov3` for built
   surfaces, `realesr-general-wdn-x4v3` for grass, rock and trees, and original
   grain put back on the asphalt. No single network was best at both.
5. **Is the style kept?** Yes, with one exception: very small lettering (the STOP
   sign, some billboards) becomes sharper but not more readable, and its shapes
   are partly invented.
6. **Is it stable in motion?** More stable than the baseline; see below. The
   networks run once on the still course, so nothing can flicker between frames.
7. **Is the cost reasonable?** Yes. Mode D takes less time per frame than the
   baseline on an integrated GPU. The costs are pack size and generation time.
8. **Is it worth a milestone?** Yes.

## How it works

`src/app/race/hd/` draws the same simulation state again with OpenGL. The car
uses the original projection routine with 16 times finer rows, so its faces,
light levels and draw order are the original ones. Visibility, shade, smoke, skid
marks, sparks, damage plume, explosion parts, start lights, position arrow,
minimap and HUD are all drawn natively. Nothing in B, D or E is an enlarged
640x480 picture, and there is no post-processing. Mode A is the untouched
existing picture, enlarged with nearest neighbour to 1440x1080. C is also drawn
at 640x480 and enlarged that way.

The enhancement pipeline is `mcr_hd_export` (decodes the DAT, read only), then
`enhance.py` (networks, mixing, BC7 packs), then the game. The course is
processed in overlapping pages with 32 pixels of context, so there are no page
seams. A second run from an empty folder gave byte-identical packs.

### Is it still the same picture?

Observed: the new renderer was run at 640x480 with original textures and compared
with the baseline at 60 points over three laps. A median of 99.7% of world pixels
match (within 12 of 255; worst point 99.4%), the HUD differs by at most 0.14% and
the status strip not at all. The rest is texel rounding on the car and smoke. No point
matched better when shifted by a pixel. The explosion sequence matches to 99.8%.
This compares two native renderers; no new run of the original game was made.

## Measurements

Intel Iris Xe (Tiger Lake GT2), 8 threads, 15 GB RAM, Mesa. Offscreen, no vertical
sync, `glFinish` in every frame, 1351 frames of autopilot driving.

| Mode at 1920x1080 | Median ms | Mean ms | 99th percentile ms |
| --- | --- | --- | --- |
| A | 3.00 | 3.10 | 5.15 |
| B | 2.94 | 3.73 | 8.77 |
| C | 1.47 | 2.04 | 5.30 |
| D | 2.03 | 2.69 | 7.74 |
| E | 1.89 | 2.46 | 6.99 |

At 2560x1440 the medians are 3.55 ms (A) and 2.73 ms (D). These are times on an
otherwise idle machine, not frame rates of a visible window.

| Item | Result |
| --- | --- |
| Shimmer left after removing camera motion, mean of 255 | A 3.69, B 0.79, C 2.53, D 1.25 |
| Process memory | 95 MB without the experiment, 113 MB in B and D |
| GPU memory in B and D, as reported by the driver | 0.8 to 1.0 GB, 393 MB of it packs |
| Pack load | 0.1 to 0.5 s original, 0.3 to 1.4 s enhanced |
| Pack size, 4x / 3x / 2x / original | 297 / 179 / 95 / 96 MB (original is uncompressed) |
| Generation, `original mix` | 299 s, of which networks 180 s |
| Generation, `photo` pack | about 36 minutes, networks 34 |

Driver-reported GPU memory of the *existing* renderer grew to several GB in the
offscreen runs, with and without this experiment. Whether that also happens in a
visible window was not checked.

## Texture experiments

Seventeen model and scale combinations ran on eight crops of real course art. The
time covers all eight 224x168 crops, start-up included. The last column shrinks the result back and
compares it with the input: it measures faithfulness, not beauty.

| Model | Seconds | Round trip dB | Verdict |
| --- | --- | --- | --- |
| animevideov3 4x | 1.8 | 32.3 | Best on lines, kerbs, signs; flattens asphalt |
| general-wdn-x4v3 4x | 2.5 | 30.5 | Best on grass, rock and trees |
| general-x4v3 4x | 2.5 | 29.3 | Similar, less natural |
| RealESRGAN x4plus 4x | 34.7 | 28.6 | Broken lines, invents flowers in trees, very slow |
| RealESRNet x4plus 4x | 34.6 | 31.9 | Soft, keeps the steps |
| x4plus-anime 4x | 11.2 | 28.2 | Wipes out foliage |
| Real-CUGAN n0 4x, conservative 2x | 3.1, 2.5 | 31.2, 31.0 | Turns ground into cartoon cells, shifts colour |
| waifu2x photo 2x, 4x and cunet 2x | 7.5 to 12.4 | 33.3 to 39.9 | Faithful, but keeps the jagged lines |
| LSDIRplusC, NMKD-Siax 4x | 31 | 27.6, 31.9 | Turns steps into regular teeth |
| Nomos8kSC, HFA2k, LSDIRCompactC3 4x | 33.4, 32.5, 1.7 | 29.6, 30.2, 31.4 | No better than the two chosen |
| Bicubic, Scale2x | - | - | Keep the jagged lines |

**2x or 4x:** a 1080p picture shows 2.25 pixels per game pixel. The 2x pack is
almost impossible to tell from 4x there, at a third of the size.

By category: course art gains most. Car textures gain little; the network only
cleans palette noise. HUD digits work well from their own coverage mask with a
sharper edge. Fire, sparks, smoke and shadows need no network: they are drawn at
full resolution from the original sprites or shapes.

### What failed

- One network name was wrong. The tool reported success and wrote black pictures.
  The pipeline now rejects a result whose brightness changed.
- Where bridge rails, kerb and lines overlap within a few pixels, the networks
  draw scribbles instead of rails.
- Asphalt became plastic until its original grain was added back.
- Hard visibility masks showed every step of the original grid. A smoothed mask
  fixed that; thin cables and lattice are slightly rounder as a result.

## Limits

- One course, one car, Time Trial. `COURSE`, `MODEL` and `VARIANT` exist in the
  script but no other combination was tried. No opponents, weapons or menus.
- 16:9 never reached past the original art at 36 points of a normal lap. A 21:9
  view did at 5 of 36. The edge is then filled by mirroring, which is not original
  art; F8 turns it off.
- Loose parts of the explosion are not darkened in shade as the original does.
- Seeing further sideways is an advantage. Timed or LAN races would need a rule.
- The stability and timing figures come from one machine.
- Not checked: Windows, other GPUs, a visible window on a real desktop, and
  hand-driven play (input was tested with injected key events and the autopilot).

## Packaging

- **Renderer:** no new dependency. A software OpenGL driver needs about 2 seconds
  per frame, so the current renderer must stay as the fallback.
- **Packs are derived from the original art and cannot be distributed.** Players
  would generate them from their own copy.
- **Generation on Windows and Linux:** the upscaler is a small standalone Vulkan
  program and its authors publish both. The Python step would have to become C++.
- **Without a GPU:** the same program works through a CPU Vulkan driver, 5 to 14
  times slower on a small tile. Extrapolated, about an hour per course.
- **Licences:** Real-ESRGAN and its weights are BSD-3-Clause, the ncnn program is
  MIT. The converted weights of the second model come from the Upscayl
  custom-models repository, which credits Real-ESRGAN but has no licence file;
  convert them again from the official release before shipping. The other
  tested models are CC-BY-4.0, WTFPL or MIT.

## If this continues

1. Native renderer first, with original textures and an aspect setting. It is the
   safer half, needs no generation and improves every car at once.
2. Then a `mix` pack at 2x, made on first use with progress and cancel, and one
   course at a time.
3. Test the ground mask on the other 34 courses; it was tuned on this one.
4. Leave small lettering out of the networks.
5. Decide the rule for the wider view in competitive modes.

## Evidence

Everything is local and git-ignored under `build/mcre-02/`: `evidence/frames_mix`
(single frames, 1920x1080), `evidence/pictures` (same tick side by side and
enlarged crops), `evidence/movies` and `evidence/movies_raw` (synchronized
recordings of one run), `evidence/packs` and `experiments/models` (all models),
`evidence/effects`. `tools/hd_poc/evidence.py` builds the comparisons; it only
crops, enlarges, labels and tiles. Selected files are attached to the draft pull
request.
