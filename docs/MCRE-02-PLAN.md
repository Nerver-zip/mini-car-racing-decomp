---
title: "MCRE-02 production plan"
summary: "Working plan for High Definition and Texture Enhancement: checkpoint, findings, architecture decisions, milestones and the graphics coverage matrix."
category: plan
status: in-progress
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
**minimum visual quality**; Classic must not change.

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
| The 35 league courses cover 369 megapixels; course 0 has 5.9. Scaled by area from course 0: 5.9 GB of 2x packs, 18.4 GB at 4x, 5.2 hours on an Iris Xe. **Estimate.** Fun and Moon courses come on top. | Generate per course, resumable, most wanted first. 2x is the likely default. |
| Resource 357 holds 26 `BM15` sprite banks. The race code names 24. | The other two (slot 0, effect 20 and slot 21, effect 120) belong to visuals that the native game does not draw yet; see [the laser note](../analysis/evidence/MCR-13-LASER-PRESENTATION.md). They are decoded and prepared like the others. |
| Two chosen networks come from different places; the converted `general-wdn` weights have no licence file at their source. | Convert again from the official release before shipping. |

## Architecture

1. **Classic path untouched.** HD code runs only when an Enhanced graphics
   feature is effective. The existing renderer stays as the reference and as the
   fallback without a capable GPU.
2. **Race:** a second scene drawn from the same state that the Classic producers
   read (cars, effects, projectiles, smoke, HUD), in the same order, by a GL
   renderer at the output size. The Classic producers stay untouched. Split screen
   draws one view per seat.
3. **Menus:** `FrontendCanvas` records its operations (picture, frame, text, tint,
   fill) next to the pixels it already produces. The HD renderer replays that list
   at the output size with enhanced art and sharp text. The original pixels stay
   bit-identical, and every screen is covered by one mechanism.
4. **Assets:** every picture has an identity: resource, part, and hash of its
   source bytes. A resolver returns enhanced art or the original, and counts each
   fallback so that missing coverage is visible.
5. **Generation:** a separate local program, so the game gains no dependency. It
   writes to a per-user cache keyed by source hash, recipe version and scale, under
   a temporary name that is renamed when complete.
6. **Simulation:** drawing only reads state. The wider view must not alter
   activation, AI or random numbers; this needs a test, not an assumption.

Planned feature keys, each off in Classic: `hd-rendering`, `widescreen`,
`enhanced-textures` and `texture-filtering`. They do not depend on each other: the
renderer also draws on the original pixel grid, at the original or a wider width. Final names follow
the [feature registry](decisions/0005-ENHANCED.md).

## Milestones

| # | Content | Done when | Status |
| --- | --- | --- | --- |
| 1 | Checkpoint, inventory, plan, decoders for all original art | Every graphical resource has a row and a decision, and is decoded | Done |
| 2 | Production race renderer | All modes and split screen draw natively; 640x480 output matches the existing renderer | In progress |
| 3 | Menu renderer | Every screen and box draws natively, wide and with a correct pointer | Not started |
| 4 | Generator and cache | All categories, cancel, resume, invalidation and damage are tested | Not started |
| 5 | Quality per category | Every course, car and skin is reviewed in the game | Not started |
| 6 | Features, launcher, settings | Generation and choices work from the launcher | Not started |
| 7 | Packaging and licences | Linux and Windows packages build; every shipped part has a licence | Not started |
| 8 | Performance and full validation | Measurements, Classic regression and evidence are complete | Not started |

## Coverage matrix

This table decides whether the work is complete. *Treatment* is a plan until the
status says otherwise. **None of the rows is complete.** "PoC" means shown in one
race of the proof of concept only.

| Resource | What it is | Drawn by | Planned treatment | Status |
| --- | --- | --- | --- | --- |
| 0-34 | League courses | Tile raster | Networks per ground type, grain restored | PoC: course 0 |
| 35-39 | Moon courses | Tile raster | As above, mask to be tuned for lunar ground | Open |
| 40 | Valid course, 13520x5328 with its border, that no known selector names | Direct launch only | As league courses | Open |
| 41-51 | Fun worlds | Tile raster | As league courses | Open |
| 52-102 | Course preview routes | Menu | Redrawn from their point data | Open |
| 103-108 | Preview landscapes | Menu | Network | Open |
| 110-124, 179-181 | Windows, buttons, fields, tabs, icons, garage slot and level | Menu | Edge-aware enlargement; network where it is better | Open |
| 125-138 | Emblems and rating emblems | Menu, results | Network, alpha kept | Open |
| 139 | Pointer animation | Menu, pause | Edge-aware enlargement | Open |
| 140-152, 154, 157, 182-189 | Full screens and garage blueprints | Menu | Network, wide layout per screen | Open |
| 153 | 126x79 picture | Not known | Find a consumer | Open |
| 155, 156 | New league title, English and German | Results | Coverage enlargement | Open |
| 158-178 | Garage items, animated | Garage | Network, same treatment for all frames | Open |
| 198-226, 229-242 | HUD digits, labels, strips, icons, banners | Race HUD | Coverage enlargement; icons by network | PoC: part |
| 227, 228 | Status strip and health | Race HUD | Network | PoC |
| 243-252 | German HUD text | Not used in English play | Same treatment, decision needed | Open |
| 253-356 | 8 car models with 13 skins | Race, menus, results | Network, grain restored, same recipe for all skins | PoC: one car |
| 357 | Effect sprites and four projectile meshes | Race | Drawn at output size; networks only if they help | PoC: 4 banks |
| 358, 359 | Intro and ending movies, 320x168 | Movie player | To be compared: filter only, or generated frames | Open |
| Program file | Wheel texture, smoke noise, weapon tables, wreck meshes | Race | Wheel as car art; the rest is drawn by rule | PoC: part |
| FONT6, FONT8 | Menu and name-tag fonts | Menu, split screen | Sharp text at output size | Open |

Resources without pictures: 109 (a table of nine triples, no picture), 190-197 and 360-424
(audio, to be confirmed entry by entry).

## Validation

- **Classic:** both presets, the frame comparisons and the
  [state oracle](QA-HARNESS.md#differential-state-oracle) on the final commit.
- **Same picture:** the HD renderer at 640x480 with original art against the
  existing renderer, per mode. The proof of concept reached a median of 99.7% of
  world pixels.
- **Assets:** a check that walks the inventory and fails on a missing, wrongly
  sized or unexpected fallback entry.
- **Evidence:** the same tick in original, Classic, proof of concept and final.
