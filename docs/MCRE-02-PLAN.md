---
title: "MCRE-02 production plan"
summary: "High Definition and Texture Enhancement: checkpoint, findings, architecture decisions, milestones and the graphics coverage matrix."
category: plan
status: current
tags:
  - enhanced
  - rendering
  - textures
  - coverage
---

# MCRE-02 production plan

The [proof of concept](MCRE-02-POC-REPORT.md) drew one Time Trial race in native
Full HD with locally enhanced art. The owner validated it. This plan turns it
into an Enhanced feature for the whole game. The proof of concept is the
**minimum visual quality**; Classic must not change. The
[validation report](MCRE-02-REPORT.md) has the results.

## Checkpoint

- Git tag `mcre-02-poc` on `5df64a8` keeps the validated code.
- Its recordings, pictures, experiments and the `original`, `mix` and `mix2x`
  packs are copied to the ignored folder `analysis/raw/mcre-02/poc`, with
  `SHA256SUMS`. New evidence goes beside it, never over it.

## Findings that shape the work

Measured or read from this repository on 2026-12-22.

| Finding | Consequence |
| --- | --- |
| The proof of concept covers one local car in Time Trial. Opponents, weapons, pickups, Fun, Versus, Championship, split screen and pause boxes are not drawn by it. | The race renderer needs the full draw order of `RaceCompositor` and `NativeRenderer`. |
| Menus are composed in software on a 640x480 RGB565 canvas. | They need their own native path. |
| `RaceCompositor::compose` loads HUD art while drawing, but destruction, effects and opacity advance in the step callbacks. | The second renderer can read the state without running the Classic pass. |
| The 35 league courses cover 369 megapixels; course 0 has 5.9. Scaled by area from course 0: 5.9 GB of 2x packs, 18.4 GB at 4x, 5.2 hours on an Iris Xe. **Estimate** made before the work; the report has measured values. | Generate per course, resumable, most wanted first. 2x is the likely default. |
| Resource 357 holds 26 `BM15` sprite banks. The race code names 24. | The other two (slot 0, effect 20 and slot 21, effect 120) belong to visuals that the native game does not draw yet; see [the laser note](../analysis/evidence/MCR-13-LASER-PRESENTATION.md). They are decoded and prepared like the others. |
| Two networks of the proof of concept came from different places; the converted `general-wdn` weights had no licence file at their source. | Both are now converted from the official release. |

## Architecture

1. **Classic path untouched.** HD code runs only when an Enhanced graphics
   feature is effective. If it cannot start, or fails in the middle of a race, the
   reason is logged and the Classic renderer draws.
2. **Race** (`src/app/race/hd/`): built from the same `DriveScene` as the Classic
   picture, in the same order, by a GL 3.3 renderer at the output size. Split
   screen draws one view per seat.
3. **Four independent features:** `hd-rendering`, `widescreen`,
   `enhanced-textures`, `texture-filtering`. Without native rendering the scene is
   drawn on whole original pixels in a surface 480 lines high and enlarged like
   the Classic picture.
4. **Layout** (`hd::place_screen`): 480 lines and 640 to 1140 columns. The
   original 640 columns stay in the middle; the race display moves to the edges.
5. **Filtering:** original art is drawn with nearest or crisp sampling, or bicubic
   with the filtering feature. Enhanced art uses trilinear, or with that feature
   four samples when it is reduced and bicubic when it is enlarged.
6. **Art identity:** `formats::ArtId`, archive entry and frame. Pictures in the
   program file count as entry 1000.
7. **Menus:** `FrontendCanvas` records its operations next to the pixels it already
   makes. The HD renderer replays that list, so one mechanism covers every screen
   and the Classic pixels stay bit-identical.
8. **Wide menus:** the 4:3 screen stays centred. The sides show a soft, dark copy
   of it, so no menu is stretched or cropped.
9. **Course pages** are loaded by worker threads as the view moves, with a limit on
   the pages that stay in graphics memory.
10. **Cache:** one file per archive entry, scale and recipe version, written as
    `.part` and renamed when complete. Its stamp holds the SHA-256 of the source
    entry, the recipe and the scale; every picture has a CRC-32. A missing, damaged
    or outdated picture is replaced by the original and counted.
11. **Cache place:** `enhanced-art` in the user folder, not the launcher's `cache`,
    which the launcher may clear.
12. **Generation** is a command of the game program (`--art`) that reports JSON
    lines. The launcher runs it as a process of its own, so stopping and crashing
    are safe. It goes on where it stopped, entry by entry. It holds the lock of a
    running game; the launcher pauses it while the game runs.
13. **Networks** run in our own code: OpenGL 3.3 shaders, or the processor (AVX2
    where present). There is no other runtime, service or download.
14. **Weights** are converted by `third_party/real-esrgan/convert.py` from the
    official BSD-3-Clause release and are part of the program.
15. **Sizes:** 2x is the default and shows nearly all of the gain. 4x is optional.
16. **Movies** (entries 358 and 359) are scaled smoothly while they play. They are
    320x168 with heavy compression; generated frames would flicker.
17. **Course routes** are drawn as lines at the output size, without generated art.
18. **Placeholders** in the original art, which the game always covers, are cleared
    when decoding (grey cells in 182-189, the inside of 181, a corner of 110).
19. **Software OpenGL** gets unpacked textures, because it decodes BC7 per pixel.
20. **Noise:** where a wide grey surface is noise as fine as its pixels (coarse
    snow, moon dust, water), both networks draw strokes that the original does not
    have. 70% of the result there is a plain bicubic enlargement. Lines, rails and
    earthy ground keep their network.
21. **Simulation:** drawing only reads state.

## Milestones

| # | Content | Done when | Status |
| --- | --- | --- | --- |
| 1 | Checkpoint, inventory, plan, decoders for all original art | Every graphical resource has a row and a decision, and is decoded | Done |
| 2 | Production race renderer | All modes and split screen draw natively; whole-pixel output matches Classic at 640x480 | Done |
| 3 | Menu renderer | Every screen and box draws natively, wide and with a correct pointer | Done: every menu state seen at 1920x1080 and compared on whole pixels |
| 4 | Generator and cache | All categories, cancel, resume, invalidation and damage are tested | Done: 299 files, all current |
| 5 | Quality per category | Every course, car and skin is reviewed in the game | Done |
| 6 | Features, launcher, settings | Generation and choices work from the launcher | Done on Linux |
| 7 | Packaging and licences | Linux and Windows packages build; every shipped part has a licence | Done; tests also pass on native Windows |
| 8 | Performance and full validation | Measurements, Classic regression and evidence are complete | See the [report](MCRE-02-REPORT.md) |

## Coverage matrix

This table decides whether the work is complete. Every archive entry and both
pictures of the program file have a row; `hd-art-catalog-local-asset` fails if
an entry is missing from the catalogue in `src/hd/art_catalog.cpp`.

*Drawn*: native at the output size. *Made*: enhanced art comes from the
generator. *Same picture*: on whole pixels with original art, against Classic at
640x480 (see [Validation](#validation)). *Seen*: looked at in the game at
1920x1080 with every feature on.

| Resource | What it is | Treatment | Drawn | Made | Same picture | Seen |
| --- | --- | --- | --- | --- | --- | --- |
| 0-34 | League courses | Network for built surfaces, another for grass, rock and foliage, grain and mean colour of the original kept, mirrored past the edge | Yes | Yes | All 35 | Yes |
| 35-39 | Moon courses | As above | Yes | Yes | All 5 | Yes |
| 40 | Valid course that no known selector names | As above, made with the Moon group | No way to reach it | Yes | - | As a picture |
| 41-51 | Fun worlds | As above | Yes | Yes | All 11 | Yes |
| 52-102 | Course preview routes | Lines from their point data at the output size | Yes | Not needed | Menus | Yes |
| 103-108 | Preview landscapes | Network | Yes | Yes | Menus | Yes |
| 109 | Table of nine triples | No picture | - | - | - | - |
| 110-124, 179-181 | Windows, buttons, fields, slider, checkbox, tabs, icons, garage slot and level | Network; placeholder cells cleared | Yes | Yes | Menus | Yes |
| 125-138 | Emblems and rating emblems | Network, transparency kept | Yes | Yes | Menus | Yes |
| 139 | Pointer animation | Network, transparency kept | Yes | Yes | Menus | Yes |
| 140-152, 154, 157, 182-189 | Full screens and garage blueprints | Network, centred, sides filled with a soft copy | Yes | Yes | Menus | Yes |
| 153 | 126x79 picture that no known code uses | Network, so that nothing is missing if a use is found | No use known | Yes | - | As a picture |
| 155, 156 | New league title, English and German | Sharp edges from the stored coverage | English | Yes | Menus | English |
| 158-178 | Garage items, animated | Network, the same recipe for every frame | Yes | Yes | Menus | Yes |
| 198-225, 233-242 | HUD digits, labels and banners | Sharp edges from the stored coverage | Yes | Yes | Races | Yes |
| 226-232 | Status strips, health, ammunition and equipment icons | Network | Yes | Yes | Races | Yes |
| 243-252 | German race banners | As the English ones. Only the English game is in scope, so no player sees them | Not used | Yes | - | As a picture |
| 253-356 | 8 car models with 13 skins | Network, grain kept, one recipe for all skins; drawn as meshes | Yes | Yes | Races, garage | All 104 |
| 357 | 26 effect sprite banks and four projectile meshes | Soft enlargement: smoke, fire and sparks have no detail to restore | 24 banks; no use of the other two is known in the native game | Yes | Races | Yes |
| 358, 359 | Intro and ending movies, 320x168 | Smooth scaling while they play; generated frames of these heavily compressed movies would flicker | Yes | Not needed | - | Yes |
| 190-197, 360-424 | Sounds | No picture | - | - | - | - |
| Program file: wheel texture | One wheel for all cars | As car art | Yes | Yes | Races | Yes |
| Program file: smoke noise, weapon tables, wreck meshes | Data the race draws from | Drawn by rule at the output size | Yes | Not needed | Races | Yes |
| FONT6, FONT8 | Menu and name-tag fonts | Sharp edges from the stored coverage | Yes | Not needed | Menus | Yes |

## Validation

- **Classic:** both presets, the frame comparisons and the
  [state oracle](QA-HARNESS.md#differential-state-oracle) on the final commit.
- **Same picture:** the HD renderer at 640x480 with original art against the
  existing renderer, per mode. The proof of concept reached a median of 99.7% of
  world pixels.
- **Assets:** a check that walks the inventory and fails on a missing, wrongly
  sized or unexpected fallback entry.
- **Evidence:** the same tick in original, Classic, proof of concept and final.
