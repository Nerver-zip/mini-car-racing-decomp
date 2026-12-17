---
title: "Options car graphics and realistic shadow"
summary: "What the Car Graphics and realistic car shadow settings change in the original, the Time Trial overrides, the native 2x2 path and the matched-tick comparison."
category: evidence
status: current
tags:
  - frontend
  - rendering
  - evidence
---

# Car graphics and realistic car shadow

Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

## Static reading

The settings are the first two dwords of the profile buffer (`0x46f1f8`,
returned by `0x44ed20`): `Car Graphics` `0` Normal, `1` Good, `2` Excellent;
shadow `1` unchecked, `2` checked.

- Besides the Options dialog, defaults, load/save and slot copies, the only
  reader found among the callers of `0x44ed20` is the race view setup
  `0x41eec9` (no other direct reference to the two addresses exists).
- `0x41eed3..0x41ef98`: when coordinator `+0x16d8 == 1` (set to 1 by the Time
  Trial initializer at `0x422303`) the shadow value is forced to `2` and a
  graphics value of `0` becomes `1`. Both values are then stored in the view
  (`+0x40c`, `+0x410`).
- So in the Time Trial the shadow box has no effect and Normal draws as Good.
- The level becomes mesh renderer `+0x174` (`0x41349e`). Level `1` uses two
  samples per pixel in x; level `2` also doubles the y scale
  (`0x4134eb..0x4134f6`), places and clips in the doubled grid
  (`0x4158a0..0x4159d0`) and resolves 2x2 (`0x414e3b..0x415015`, ghost
  `0x4151a5`). The shadow projection undoes the scale (`0x413ad9..0x413af0`),
  so **inferred**: the shadow does not change with the level.
- The car selector preview sets its own mode 2 and does not read the setting
  ([picker evidence](MCR-06-VEHICLE-APPEARANCE.md)).
- Other modes (`+0x16d8` of `0` or `2`) use the stored values, including
  Normal (one sample) and the unchecked shadow. Normal outside the Time Trial
  is reconstructed by MCR-17 ([below](#normal-outside-the-time-trial-mcr-17)).

## Native

`Excellent` now draws the Time Trial car, ghost and destruction debris with two
sample rows (`--car-graphics`, passed by the frontend). Normal and Good use the
unchanged path, and the shadow box is intentionally not read by the race.

## Comparison

**Observed** 2026-11-30, headless Wine, QA shim, scenario `left_turn`, course 0,
model 2, profile dwords set per run and the profile restored afterwards. Frames
are pre-HUD at ticks 0, 119, 180, 240 and 359; native captures one tick later
(harness convention). Counts are pixels differing by more than 8 in any 8-bit
channel inside the 120x120 box at `(260,170)` around the car.

| Pair | 0 | 119 | 180 | 240 | 359 |
| --- | --- | --- | --- | --- | --- |
| Original Good against Excellent | 928 | 1007 | 768 | 768 | 582 |
| Native Good against original Good (unchanged default) | 4 | 10 | 256 | 229 | 43 |
| Native Excellent against original Excellent | 5 | 37 | 268 | 237 | 42 |
| Native Good against original Excellent (before this change) | 933 | 999 | 1051 | 983 | 634 |

- Original Normal against Good, and shadow checked against unchecked: all five
  frames are byte-identical, and the exported telemetry is identical.
- Whole-frame counts at Excellent are within 27 pixels of the Good counts. At
  tick 119 the extra car-box pixels are on the rows and columns that already
  differ at Good; their cause is **unverified**.
- A `false_start_long` capture at Excellent matches at tick 0 (5 pixels). Its
  later frames are not comparable because that batch replay does not reproduce
  the false start; destruction was compared in the live session below.

```sh
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/fe24/aa2-sh1 --car-graphics 2 \
  --out-dir analysis/raw/fe24/cmp-aa2-n2
```

## Ghost and destruction debris at Excellent

**Observed** 2026-11-30, headless Wine, QA shim in interactive mode, the
recorded false-start inputs of the [ghost note](FRONTEND-GHOST.md) (course 0,
model 2), profile dword `0` set to `2` for one run and left at `1` for a second
run of race 1; profile restored. Native frames come from the live frontend at
the same race ticks, with a synthetic profile (driver emblem 8, the same
paint). Comparison is exact RGB565 over 640x460 without the two HUD boxes
`(0,0)-(150,110)` and `(440,0)-(640,75)`.

Sensitivity: between the two settings the original frames differ in 1,329
pixels at tick 30 and 77 to 480 pixels at the debris ticks 60 to 150.

Race 2 (ghost):

| Race tick | 30 | 60 | 90 | 450 | 480 | 510 | 570 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Native Excellent against original Excellent | 0 | 0 | 0 | 380 | 380 | 380 | 380 |
| Native Good against original Excellent | 1631 | 1312 | 1312 | 1692 | 2897 | 2666 | 2160 |

The ghost is visible at 30 and from 480; no differing pixel is on it. The 380
pixels are the four starting lamps, also present without a ghost.

Race 1 (destruction at tick 41, respawn near 478), sampled at 30, 48, 60, 72
and every 30 ticks from 90 to 510:

- Ticks 30, 48 and 60: 0 pixels.
- Ticks 72 to 450 contain only the following, with identical counts for the
  default pair (original and native at Good):
  - `False Start!` banner, 1,849 pixels in `(257,40)-(383,62)`: the native
    capture includes it, the original pre-HUD stage does not. The banner itself
    is not compared here.
  - Starting lamps, 380 to 765 pixels.
  - Tick 120 only: 387 pixels in `(355,140)-(396,157)`, where native draws part
    of an effect over the fence and the original cuts it along a slanted edge.
    **Unverified** cause (sprite occlusion is inferred).
  - Tick 90 only: one further pixel.
  - So no debris pixel is specific to Excellent.
- After the respawn, ticks 480 and 510, outside the lamps: 237 and 266 pixels
  at Excellent, 80 and 147 at the default. They are on the car, its shadow
  outline and a road line within `(275,139)-(367,251)`. Cause
  **unverified**; the size is that of the car residual above.

No native change was needed. Captures and the comparison script are ignored
under `analysis/raw/fe24x/`; the original run is the ghost note's drive
commands plus one `STEP` per recorded span. The native side is:

```sh
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-time-trial-ghost-destruction-excellent.json
```

## Remaining Time Trial pixels recovered (2026-11-30)

Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. Supersedes
the "cause unverified" entries and counts of the previous section.

**Observed** in the instructions:

- Respawn shadow: `FUN_0040b9c0` gives the shadow the mean of the car's and the
  ground's pitch and roll (`+0x7c0/+0x7c4`, `0x40bc06..0x40bc5c`) and takes the
  height at the render position `pos - forward * +0x7dc`
  (`0x40bada..0x40bb15`, `0x40bbcf..0x40bbff`). Angles are truncated to 16-bit
  turns. Native used the car's full pitch.
- Destruction effect: `FUN_00423c50` builds course visibility runs under a
  type-1 sprite before `FUN_00401120` draws it (`0x423f4c..0x423f66`); runs
  meeting mask 6 (ground) or 4 (above) are skipped. Native drew the fireball
  unmasked.
- `FUN_0043c390` draws race messages only while the race tick modulo 120 exceeds
  60 (`0x43d757..0x43d764`), and skips the minimap marker of a destroyed driver
  (`0x43d1bb..0x43d1c3`). Native phased the `False Start!` blink from the
  crossing and kept the marker.
- Status strip: DAT 227 is the 640x20 strip, a type-1 palette run image drawn by
  `FUN_0043e710`. It replaces the fitted block-mean table (former D-11).
- Starting lamps: DAT 357 holds a two-frame 14x13 `BM15` bank (11x11 red and
  green discs). It replaces the fitted ring discs. The caller that selects the
  bank was not traced (**inferred** from the frames matching).

**Observed** frames, headless Wine, same recorded false-start inputs, ticks 30,
48, 60, 72, 90 and every 30 to 510 of race 1. A second original run at the
default setting also saved the post-HUD 640x480 frames. Native post-HUD frames
differ from them in 19 pixels (13 over 8 levels) at every tick, all on the
corners and edges of the health-slot bevel (`x` 160..163 and 207..211, `y`
461..468), which native draws flat; the original slot sprite was not decoded.
Banner, lamps, marker, effect, car and shadow have no differing pixel.

The anti-aliased pre-HUD comparison and the ghost race are recorded in the
[report](../../docs/FRONTEND-REPORT.md#measured-remaining-differences).

```sh
xvfb-run -a -s "-screen 0 640x480x24" python3 \
  analysis/scripts/mcr-frontend-scenario.py \
  analysis/qa_harness/scenarios/frontend-time-trial-ghost-destruction-excellent.json
```

The post-HUD, pause, finish and drift comparisons used temporary local drivers
that were not kept; the shim writes post-HUD frames to `frames_full` in its IO
directory.

## Left-turn comparison after the corrections

Cached originals of the first comparison, default and `Excellent`
(`mcr_qa_harness.py compare --car-graphics`), car box ticks 0, 119, 180, 240,
359: `Excellent` 0, 0, 222, 140, 18 (before 5, 37, 268, 237, 42); default 0, 0,
220, 141, 18 (before 4, 10, 256, 229, 43). The differing pixels are in the drift
smoke; its cause is **unverified**. Outside the box, 11x11 discs are lamps that
the replay comparison does not draw. Telemetry stays within `1e-5`.

**Observed** the same day, new headless capture of `c8_offroad_dust`
(`mcr_qa_harness.py capture-original`, then `compare` with and without the
post-contact anchor recomputation): pixels over 8 levels at ticks 500..1736 were
103..625 with it and 0..238 without it, no sampled tick worse.

## Drift smoke cause (2026-11-30)

**Observed.** `SMOKE_DUMP=1` in the shim configuration redirects the only
`FUN_0043a090` call (`0x439f25`) and writes each captured quad, its projected
vertices and first puff to `smoke_quads.bin`; each step also writes
(`[+0x41074]`, smoke gate) to `smoke_gate.bin` (pool `coord+0x3405c`, gate
`+0x62d4`). `left_turn`, ticks 180, 240 and 359, compared with a temporary print
of the native quads at the same ticks:

| Difference | Original evidence | Native correction |
| --- | --- | --- |
| Ring-slot phase: sequences 46,45,42,39 against native 46,43,40,37 at tick 180, so different positions, alpha and noise rows | Gate after coordinator tick `g` is `(-g) mod 3` in 720 rows; sim tick 0 is `g` = 360 | Pool starts at 0; green-start replays first advance 359 steps |
| Wheel strips drawn 3, 2, 1, 0 | Type-2 nodes are prepended to `+0x1ac08` (`0x42473f..0x424748`) | Viewer submits wheels in reverse |
| Across and along texture coordinates share one register | `0x43a3f5..0x43a432` packs `across<<16 \| along`; `0x43a552..0x43a691` adds the packed step, so a negative along step carries into across | Same packed 32-bit step |

After the corrections all quad fields match at the three ticks except 16.16
`x`, off by at most 2/65536. A trial that rounded the transform once, as at
`0x439d6e..0x439d8e`, changed no measured pixel and was not kept. Packing alone
changed one pixel. The `+0x13` pointer stored at quad `+0x2c` is not read by
`0x43a090`.

Matched ticks, `Excellent` (default in parentheses), car box pixels over 8
levels: tick 180 222 to 0 (220 to 0), 240 140 to 8 (141 to 8), 359 18 to 1
(18 to 1). **Unverified:** the cause of the 9 remaining pixels (screen column
292 at tick 240, one pixel at 359; at most 58 levels).

**Unverified:** that the interactive session's countdown step count equals the
original's coordinator count, and the steps between the gate write of 2
(`0x412fb4`) and coordinator tick 0.

**Rechecked 2026-12-02.** Reused `analysis/raw/fe24/aa1-sh1` (Good,
course 0, model 2) against the current native worktree with the documented
`mcr_qa_harness.py compare` command and `--car-graphics 1`. In the same
120×120 car box, pixels differing by more than 8 levels were 0, 0, 0, 8, 1 at
ticks 0, 119, 180, 240, 359. At tick 240 the eight coordinates are x=292,
y=228–233 and 236–237; at tick 359 the remaining coordinate is (298,236).
The 360 aligned telemetry ticks have no divergence at the harness tolerances.
The result is under ignored `analysis/raw/rea-smoke-recheck/`. This confirms
reproducibility, not the cause of the residual pixels.

REA 6.9 / Ghidra 12.2 independently analyzed `FUN_0043a090` in the
hash-pinned executable (evidence ID
`ev_75f33f9b28c6047bb84d7f1a86082d98d8f80f638949f6c057134f97b83004c1`,
local ignored dossier `analysis/raw/smoke-rea-function.json`). It supplies
static function and instruction evidence only; the destination pixels and
visibility spans still require runtime comparison.

**Runtime probe, 2026-12-02.** With `SMOKE_DUMP=1`, the existing
hash-verified call hook was extended to record RGB565 values before and after
each original smoke quad at x=292, y=228–237 and (298,236). The isolated
`left_turn` replay completed 360 simulation ticks; its five pre-HUD frames are
byte-identical to the cached Good reference. At tick 240 (16 quad calls) and
tick 359 (12 quad calls), none of those sampled RGB565 values changed during
any of the calls. At tick 240, six of the sampled final-frame pixels were
changed by later rendering after the last sampled smoke call; the other two
retain the same value. At tick 359, (298,236) also retains its last sampled
value. This shows that the original smoke calls make no observable change at
these positions in this run; it does not distinguish zero-alpha blending from
visibility clipping or prove which native operation caused the divergence.
The raw fixed-size records and verified hook log are in ignored
`analysis/raw/smoke-pixel-trace/qa-io/`; the local capture driver is
`analysis/raw/smoke-capture.py`. The probe reads the frame pointer, word stride,
and dimensions at context offsets `0x2800`, `0x2890`, `0x2894`, `0x2898`;
`0x43a255..0x43a266` confirms the pointer and word-stride use.

**Native per-quad probe, 2026-12-02.** A temporary diagnostic build, restored
immediately after launch, recorded RGB565 before/after each native quad. In the
same replay, original and native quads were paired by all four projected
vertices (equal y and x within 5/65536). Unlike the original, the paired
native quads changed x=292 at y=228–233 and 236–237 on tick 240, and
(298,236) on tick 359. At those coordinates the original before values equal
the native before values. Thus the extra color originates in those native
smoke-quad rasterizations, not a preceding background difference. The run and
its diagnostic log are ignored under `analysis/raw/smoke-native-instrumented/`;
the ordinary native viewer was rebuilt after the temporary probe. The remaining
question is whether clipping or alpha/noise calculation suppresses each
original write.

**Visibility endpoint correction, 2026-12-02.** In the paired native quads,
the affected x=292 and x=298 pixels were exactly the boundary between a
code-4 visibility run and a code-0 run. Native formerly treated the endpoint
as exclusive. The original checks `end < x` at `0x43a490..0x43a4a5` and
advances to `end + 1` at `0x43a4d8..0x43a4e8`, so that endpoint belongs to
the preceding run. The native smoke compositor now applies that rule; a
synthetic boundary regression checks that the endpoint is occluded and the
following pixel is visible. A second original runtime attempt to dump the
visibility rows timed out before entering the race; the instruction evidence,
previous pixel trace, matched quad positions and corrected output support this
specific diagnosis, but the original row codes were not independently dumped.

Cached Good and Excellent `left_turn` references, course 0/model 2: the car
box has 0 pixels over 8 levels at each of ticks 0, 119, 180, 240 and 359 after
the correction (previously 0, 0, 0, 8, 1). For Good, whole-frame counts are
388, 388, 0, 191, 388, with no newly divergent pixel over 8 levels versus the
previous native output; the remaining full-frame differences include the
previously recorded replay lamp discs. Excellent has the same counts. These
results cover the sampled settings, course and ticks, not all smoke or dust
configurations. Results are ignored under `analysis/raw/smoke-boundary-fixed/`
and `analysis/raw/smoke-boundary-excellent/`.

## Normal outside the Time Trial (MCR-17)

Static reading of the canonical executable (**observed** in the instructions,
2026-12-16). Every race model gets its level from view `+0x40c` through the
creators `0x4237c0`, `0x423600` and `0x424de0` (reads at `0x4237d6`,
`0x42361b`, `0x424dfb`). `0x4237c0` builds the per-driver vehicles, the
DAT 357 type-0 objects (the projectile meshes) and both kinds of destruction
debris, so all of them follow the setting.

| Step | Level 0 Normal | Levels 1 Good and 2 Excellent |
| --- | --- | --- |
| Scale (`0x4134cf..0x4134f6`) | x and y unscaled | x doubled; y doubled at 2 |
| Target (`+0x14c`) | the frame, descriptor `+0x0` | the sample buffer, descriptor `+0x14` |
| Origin alignment (`0x413d12..0x413d4a`) | none | odd x moves left; odd y moves up at 2 |
| Bounds out (`0x413700`) | divided by 1 | x divided by 2; y by 2 at 2 |
| Placement (`0x4156c0`) | absolute, unclipped; rejects y+h<0, x+w<0, x≥w, y≥h (`0x4156c6..0x41576f`) | bounding-box clip (`0x415770`, `0x4158a0`) |
| Buffer clear (`0x4159f3..0x415a12`) | none | cleared |
| Visibility spans (`0x4137a0`) | kept in pixels; row table rebased by `y·4` | both endpoints doubled |
| Draw (`0x413df0`) | the same face rasterizers `0x4142e0` and `0x4148e0` | same |
| Resolve | none | `0x414d00`, or `0x415020` when `+0x2d1` |

- The face rasterizers are level-agnostic. They clip rows to `[0, +0x290)`
  and columns to `[0, +0x294)`, take the first visibility run whose right
  endpoint is ≥ x, skip runs whose code meets the mask, and write each
  covered sample as a word. Level 0 therefore writes every covered pixel
  directly, black included, without coverage flags or averaging.
- The visibility row index is `y >> (level == 2)`. The level-0 add-back at
  `0x413835` is unreachable.
- Sprites (type 1, `0x424de0`) receive the level, but sprite init `0x401010`
  copies only descriptor `+0`, `+4`, `+8`, `+0xc` and `+0x3c`, so sprites
  ignore it.
- The blend flag `+0x2d1` comes from scene record byte `+0x2a`. Its only
  writer is ghost playback (`0x40e951`, FUN_0040e6c0). That runs only when
  `+0x413ed` is set, which happens only in the Time Trial (`0x42275c`; the
  Versus, Fun and Championship initializers clear it). No translucent model
  exists outside the Time Trial, so translucency at Normal never occurs.
- The Time Trial override is `0x41eedd..0x41eeee` in FUN_0041ed10: the
  shadow is forced to `2`, and graphics `0` becomes `1` (`ebx` is zero
  from `0x41ed18`).
- **Inferred**: the projectile shadow (`0x4138d0`, `0x413a10`) undoes the
  level's scale (`0x413ad9..0x413af0`), so it is the same at every level.

### Original reference captures (MCR-17, 2026-12-16)

All runs used the canonical executable and DAT, the headless runner and the
prefix profile; the runner restored the profile after each run
(`profile_restored` in every manifest; the prefix INI read back as
`01000000 02000000` afterwards). Captures stay under ignored
`analysis/raw/qa-harness/`. Counts are pixels whose RGB565 value differs,
out of 307,200.

| Scenario | Ticks | Normal v Good | Good v Excellent | Normal v Excellent | Repeats |
| --- | --- | --- | --- | --- | --- |
| Championship local-2 medium (split screen) | 0, 360, 480 | 7,896 / 8,002 / 7,649 | 10,957 / 11,118 / 10,303 | 12,723 / 12,922 / 11,968 | each level byte-identical |
| Championship local-1 medium (one human, CPU grid) | 0, 360, 480 | 3,974 / 3,974 / 3,528 | 5,558 / 5,558 / 4,779 | 6,439 / 6,439 / 5,467 | Normal and Excellent byte-identical |
| Fun Missile fixture (`mcr17-missile-cgN`) | 504, 510 | 1,820 / 1,822 | 2,480 / 2,490 | 2,912 / 2,922 | Normal identical; Excellent see below |
| Time Trial `left_turn` (`analysis/raw/mcr17/tt/cgN`) | 20 frames | **0 at every frame** | | | |

- **Observed**: outside the Time Trial the three levels give three different
  images, and each level repeats exactly. In the Time Trial, Normal and Good
  produce byte-identical frames and telemetry, which confirms the override.
- **Observed**: the Fun Missile mesh covers 42 pixels at Normal, 45 at Good
  and 54 at Excellent (`fun_missile_mesh_pixels.bin`).
- **Observed**: the Excellent Missile repeat matches its first run in the
  upper viewport, which the comparison uses, and in projectile state and
  telemetry. It differs in 39 pixels at y 241–244, x 473–491, at the top
  edge of the lower viewport: a small dark object appears in one run only,
  at the same place in ticks 504, 510 and 529. The mesh dump differs only in
  a heap pointer (byte 23). The source of the object is **unverified**.
- **Observed**: in the Versus late-grid effects observation (seven Hard
  CPUs, seed 4294967295, two destructions with debris), Normal and Good
  differ at every one of the eleven compared ticks: 377 to 3,638 pixels,
  254 to 3,099 of them in the crash region X 224–423, Y 115–291.
  Excellent differs from Good by 550 to 5,084 pixels (302 to 4,515 in the
  crash region). Each capture and its independent repeat are
  byte-identical.
- **Observed**: with the realistic shadow on (Championship local-1), the
  three levels still differ (3,973 / 5,554 / 6,435 pixels at tick 0), and
  each level differs from its shadow-off run by 327 to 510 pixels. All
  repeats are byte-identical.
- **Observed**: Championship local-4 (four views) differs by level as well:
  Normal v Good 13,795 / 14,028 / 7,663, Good v Excellent 18,744 / 19,089 /
  9,926 at ticks 0, 360 and 480. Every repeat is byte-identical.
- **Observed**: in the Time Trial, Excellent differs from Good by 903 to
  1,345 pixels per frame while Normal equals Good, so the TT capture
  responds to the setting and the override is not an artifact.

### Native results (MCR-17)

The native renderer reads one `SampleGrid` (`include/mcr/render/sample_grid.hpp`):
`{1,1}` Normal, `{2,1}` Good, `{2,2}` Excellent. Normal places each model
with `apply_native_main_viewport_mode0` (offsets only, the four
rejections of `0x4156c6..0x41576f`), writes covered pixels directly
without coverage or averaging, and keeps visibility endpoints in pixels.
`race_view_car_graphics` maps Normal to Good in the Time Trial.
Projectile meshes and shadows are drawn at every level; the 3×3 marker
remains only for projectiles without a mesh.

Counts are RGB565 pixels that differ from the original at the same tick.

| Scenario | Ticks | Normal | Good | Excellent | Baseline Normal (drawn as Good) |
| --- | --- | --- | --- | --- | --- |
| Championship local-2 (split screen) | 0, 360, 480 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 7,896 / 8,002 / 7,649 |
| Championship local-1 (CPU grid) | 0, 360, 480 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 3,974 / 3,974 / 3,528 |
| Championship local-4 (four views) | 0, 360, 480 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 13,795 / 14,028 / 7,663 |
| Championship local-1, realistic shadow | 0, 360, 480 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | not run |
| Versus seven-CPU crashes and debris | 11 ticks, full frame | 0 at every tick | 0 at every tick | 0 at every tick | Normal v Good of the original, 377 to 3,638 |

- The Championship checks are `championship_smoke --compare-local` with
  `MCR_QA_CAR_GRAPHICS` and `MCR_QA_CAR_SHADOW`; the Versus check is
  `mcr-versus-frontend-smoke.py --compare-grid --effects --car-graphics N`,
  which stops at the first differing pixel.
- The refactor commit (explicit sample grid, no behavior change) produced
  frames byte-identical to the baseline at all three levels on local-1 and
  local-2.
- **Fun Missile, upper viewport** (`fun_missile_gameplay_compare.py`,
  original ticks 504 and 510 against native 400 and 406, projectile state
  error 0): mesh pixels that differ, of the original's 42 / 45 / 54:
  Normal 0 / 0, Good 0 / 0, Excellent 0 / 0. In the 2,400-pixel Missile
  region: 0 at every level. Baseline: Excellent 52 / 54 mesh and 76 / 85
  region pixels (the 3×3 marker, no shadow); Normal 11 / 10 and 103 / 104.
  The rest of the viewport (3,309 to 3,342 of 140,800) differs equally at
  every level and is the fixture's known camera and scenery offset.
- `fun-projectile-mesh-car-graphics-local` (CTest, Xvfb) counts the
  projectile draws at ticks 400–412 and requires a mesh and a shadow with no
  marker at every level. It failed on the commit before the fix
  (`meshes=0 shadows=0 markers=1` at Excellent) and passes after it.
- **Time Trial**: the frontend Time Trial ghost and destruction scenario at
  Normal and Good gives 26 byte-identical race frames, ghost included.
  The `left_turn` free-drive replay at Normal (mapped to Good by the
  harness) and Good gives byte-identical native frames; both differ from
  the original by 388 / 388 / 0 / 191 / 388 pixels around the car at the
  five compared ticks, the same as the baseline build, so that residual
  predates this work.
- **Elevated road** (course 10, `bridge_c10_round_trip`, eight ticks including
  the deck at 1900 and 2040 and the underpasses): the only frame-comparable
  original protocol on a layered course is the Time Trial. Original
  Excellent differs from Good by 317 to 1,621 pixels per tick, and its
  independent repeat is byte-identical (32 of 32 frames, same telemetry).
  The native free-drive replay differs from the original by Good 311 / 0 /
  0 / 0 / 0 / 0 / 198 / 183 and Excellent 0 / 0 / 0 / 0 / 0 / 0 / 198 / 183
  pixels, the same as the baseline build at both levels. These residuals
  predate this work. **Unverified**: Normal on a layered course, because
  the Time Trial draws Normal as Good and no non-Time-Trial original capture
  exists on course 10.
- **Frame time** (Release, `mcr_race_viewer` replaying the course-0 full lap,
  116 rendered frames, Xvfb with software GL, nine runs in rotating order,
  medians): Normal 2.17 ms per frame (face rasterization 0.144 ms), Good
  2.27 ms (0.195), Excellent 2.54 ms (0.337). Interleaved against the
  baseline build, Good is 2.29 against 2.34 ms and Excellent 2.71 against
  2.63 ms; run-to-run spread under background load is larger than these
  gaps. One car only; frontend races have no timing hook.
- **Persistence**: `analysis/qa_harness/car_graphics_persistence.py` runs
  five sessions, each quitting through the main menu and relaunching on the
  saved profile: Normal + shadow with Done; Excellent then Cancel (Normal
  kept); Excellent with Done; Good without shadow with Done; final check.
  Every saved profile and every Options screen after relaunch matched.
- **LAN**: `MCR_QA_LAN_CAR_GRAPHICS=0,2` and `=2,0` ran the paired Versus
  case (two rounds, 3,902 and about 1,400 ticks). Both passed the journal
  check, which compares every shared record, pause, award and ledger
  between peers. The setting is not in simulation state, the RNG, the
  protocol or the checkpoint digest.
