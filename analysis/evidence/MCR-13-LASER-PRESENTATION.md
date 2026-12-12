---
title: "MCR-13 Laser presentation path"
summary: "Original Laser scene routing and bounded visual comparison against the native projectile marker."
category: evidence
status: current
tags:
  - evidence
  - combat
  - rendering
  - mcr-13
---

# Laser presentation path

## Reference and observation

The pinned executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
the canonical DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Both hashes were checked locally. The ignored run
`analysis/raw/qa-harness/mcr13-r79-original-laser-visual-d` bought Laser for
player 0 in a two-driver world-41 Deathmatch, then pressed fire over ticks
500–505. The captured projectile state shows two ID-4 shots at tick 504 and
through tick 520. The full-screen original captures at ticks 510 and 520
show two green streaks ahead of the shooter. The earlier native single-player Laser
fixture showed two white point markers. The player layouts and camera views are
different, so this is an appearance observation, not a pixel-aligned test.

To recapture the original when the local game data and readiness references are
available (the runner uses its isolated headless mode):

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name laser-visual-repeat --drivers 2 --buy weapon:1 --model 0 \
  --world 41 --p0-key 500:506:0x40 --end-tick 570 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=520 \
  --keep-frames --iso /mnt/asphalt
```

The native evidence can be recaptured with:

```sh
MCR_QA_EVIDENCE_TICKS=400,410,420,440 xvfb-run -a \
  python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch \
  --laser-fixture --track-count 1 \
  --capture-output analysis/raw/qa-harness/laser-visual-native-repeat --timeout 120
```

## Static scene path

`FUN_00411e10` (RVA `0x11e10`) is a projectile scene-record producer: its
loop reads the projectile count from manager `+0x60b8` at `0x411e1e`, uses
48-byte records starting at `+0x2f8`, reads the weapon ID at `0x411e35`, and
selects a 20-byte weapon presentation descriptor at manager `+0x230`. The
descriptor subtype at `+0x234` selects the switch at `0x411e3f..0x411e4f`.
The original tick-510 manager snapshot has Laser ID 4's descriptor resource
ID `0xffff`, subtype 4, and subtype parameter byte 0. The same snapshot has
shot trail byte `+0x2c` equal to `0xfe` for both shots. Thus the Laser shots
in this capture do not enter either trail allocation/update branch at
`0x411a08..0x411ad8`: those branches require a nonnegative trail byte or
exactly `0xff`. The earlier suggestion that the Laser's visible streaks were
created by that trail branch was incorrect.

Subtype 4 takes `0x4120b0`, appends a scene record at `scene+0xd024`, and
writes its position pointer, layer, two direction-derived angles, and descriptor
parameter byte (`0x4120ed..0x412155`). The scene renderer's type-4 branch
at `0x42440a..0x4244ce` configures `FUN_00438760`, calls the visibility test
`FUN_00437e10`, and draws via `FUN_00437e70`. Its initializer
`FUN_00437ae0` includes the packed color `0x00ff00` at `0x437b24`, and
initializes four local vertices using coordinates `+17`, `-17`, `+4` and `-4`
at `0x437bba..0x437bfd`. The raw color and vertex constants are static
observations; their complete transform, color selection, blending, depth and
occlusion behavior still need tracing. The association of the green streaks
with this subtype-4 path was initially supported by the active ID and scene
routing; the later draw-state and before/after probes below directly isolate
the original draw contribution.

## Native and remaining work

The original placeholder described below was replaced by the native quad path
documented in the final section; the original screenshots remain historical.

The viewer now preserves the shot's weapon ID and renders ID 4 using
`draw_approximate_laser` (`src/render/fun_projectile_visual.cpp`). It projects
an oriented, green streak using the original initializer's local coordinate
constants and the existing race camera. Its conversion of those coordinates to
world units, width tuning, opaque raster, color gradient and draw order are
approximations; it does not port `FUN_00437e70` or implement original visibility
and occlusion. Other weapons still use the temporary white 3-by-3 marker; machine gun
(weapon 0) uses the subtype-3 line tracer module since pass V5.
The headless `vehicle-render-data` test checks visible direction-dependent
output and rejection of invalid inputs. The isolated native frontend Laser
fixture captures ticks 400, 410, 420 and 440 with the command above, and the
PR shows an original/native appearance comparison; their player layouts and
viewport positions still differ. Full pixel parity, movement on slopes, depth
and effect interaction remain unverified.

Recover the original type-4 transform and draw pipeline and compare equivalent
original/native combat states and viewports before claiming visual parity.
Other weapon subtypes and particle paths remain separately unresolved.
Screenshots and original traces stay in ignored local storage; the PR embeds
GitHub-hosted attachments.

## Controlled-target elimination captures

The isolated original run `analysis/raw/qa-harness/mcr13-r82-original-hit`
used the canonical executable and DAT, purchased P0's Laser, and prepared P1 at
`(5.482646, -0.439214, 0.04)` before firing. A shim preparation supplies the
second Laser round. The original trace records P1 health `60 -> 20` at tick
540 and `20 -> -20` at tick 618, both attributed to P0. The run manifest
reports verified hooks, race entry and restored profile. Frame 620 shows
`PTS: 1` in the attacker view and an explosion in the victim view.

The native single-player controlled-target fixture places a stationary target
two metres ahead, fires at ticks 400 and 480, and checks hit, elimination,
score and 120-update respawn. Its tick-520 frame shows `PTS: 1`, but the target
is outside the displayed owner view. These captures illustrate combat scoring;
the different layouts and camera views prevent an explosion or pixel-parity
comparison. The fixture previously opened its race menu after tick 480, before
the second hit and respawn could complete when capture overhead was present;
`mcr-fun-frontend-smoke.py` now waits for tick 720 before stopping this case.

The original and native screenshots are attached to the PR; the original
trace, screenshots and proprietary assets remain ignored local data. The
original run uses these additional arguments to the purchase harness:

```sh
--p0-key 500:506:0x40 --p0-key 578:584:0x40 \
--pose-um 5482646,-439214,40000,1570796,0,1000000 --pose-tick 499 \
--shim FUN_PREPARE_CAR=1 --shim FUN_PREPARE_FRONT_TICK=576 \
--shim FUN_PREPARE_FRONT_CAR=0 --shim FUN_PREPARE_FRONT_ID=4 \
--shim FUN_CAPTURE=620 --keep-frames --end-tick 680
```

The native capture used `--mode deathmatch --laser-fixture
--controlled-participants 1 --track-count 1` and
`MCR_QA_EVIDENCE_TICKS=520` with the frontend smoke command above.

## Visible native controlled target

The native controlled-target fixture can now submit its first target to the
existing car renderer. It draws the local car's mesh and material as an opaque
QA target; it is not a reconstruction of original multiplayer car selection,
depth ordering, or destruction effects. The target disappears when its fixture
state becomes inactive. The optional QA environment value
`MCR_QA_FUN_TARGET_DISTANCE=0.9` places the target within the owner camera;
without this setting the previous two-metre fixture distance remains unchanged.
The original and native runs still have different layouts and preparation.

The following isolated native fixture completed its two-hit, elimination,
score and respawn checks; its tick-410 image shows both cars and the shots:

```sh
MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_EVIDENCE_TICKS=400,410,415,420,480,490,495,500,505,510 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 \
  --capture-output analysis/raw/qa-harness/visible-target --timeout 120
```

At that stage the target explosion and independently selected appearance were unimplemented;
the native target's rendering is a fixture aid, not a visual parity claim.

The original run `mcr13-r83-original-target` used the same setup as the
preceding elimination capture, except P1 was prepared approximately 0.9 m
ahead at `(5.482646, -1.539214, 0.04)`. Verified hooks, race entry, and profile
restoration are recorded in the local manifest. The original P1 health trace
shows `60 -> 20` at tick 518 and `20 -> -20` at tick 596. Frame 510 shows
both cars and the approaching shots, and frame 600 shows the explosion and
attacker score 1. The native fixture above shows its same-model QA target
and approaching shots at tick 410, and target disappearance and score 1 by
tick 500. That earlier native build did not draw an explosion for the target. The runs have different
views, target appearances, and timing; they are illustrative, not pixel-aligned
or evidence of explosion parity.

## Controlled-target fireball

The native QA target now draws the existing original DAT 357 fireball sprite
bank, using `destruction_fireball_frame_index` and age derived from the
120-tick respawn timer. The isolated run
`analysis/raw/qa-harness/mcr13-r84-target-explosion` confirms the controlled
Laser elimination and respawn; frame 500 shows the target fireball and score 1.
The original prepared-target frame 600 shows a fireball and score 1. Their
view layouts and exact explosion ages differ, so this is visual evidence of an
effect in both runs, not timing or pixel parity. The QA target compositor does
not reproduce the original visibility runs, sprite depth ordering, particles,
or independent target model and material. Those remain unverified.

## Matched elimination offset

The missing-banner statement in this historical section is superseded by
the native reconstruction and new capture documented below.

The native `mcr13-r85-aligned` controlled-target run logs both Laser hits and
elimination at tick 494, and respawn at tick 614. The original
`mcr13-r83-original-target` trace records the elimination at tick 596. Original
frame 600 and native frame 498 are therefore each four tick labels after the
elimination. Both show the target fireball and attacker score 1, but the
original displays `Attack Bonus!` and the native frame does not. The original
is a prepared split-screen run and the native is a single-player QA fixture;
matching event-relative ticks does not align their cameras, pixels or original
presentation clocks. The missing native banner remains unimplemented: the
banner renderer exists, but this kill does not set its state. Exact banner
trigger, duration, combo and publication order require original evidence before
reconstruction.

## Beam shape: original lookup and native approximation

The enlarged original frame 510 shows a pale green-white center, soft green
edges and tapered ends; the native frame 410 has a hard-edged strip. The native
image is a real in-game capture, but its strip is generated by the explicitly
approximate `draw_approximate_laser` implementation, including a tuned width;
it is not captured original geometry or a pixel-faithful reconstruction.

Static evidence from the hash-pinned executable: subtype-4 renderer
`FUN_00437e70` calls `FUN_00438020` at `0x437ea4`. Within that rasterizer,
`0x4384c5..0x4384d9` forms a lookup index from interpolated values;
`0x4384de` reads a byte at `0x46404c + index`, and `0x4384f1` reads a second
byte at `0x46444c + index`. The initializer `FUN_00437ae0` converts the raw
values in-place once: `0x437d9e..0x437db9` converts the second table to
`floor(raw * 31 / 256)`, while `0x437dbf..0x437dda` converts the first to
`8 - floor(raw * 9 / 256)`, for 1024 entries (`0x437de1`). In the raster
pass, zero blend skips the pixel; blend 8 stores a palette result directly;
other values blend the destination with channel values using weights `a` and
`8-a` (`0x4384e4..0x4385dc`). `0x438469` also applies the per-row visibility
mask. These static observations identify the missing texture/blend path; they
do not yet reconstruct the table-coordinate interpolation, projection, palette
selection, visibility, or pixels. The locally read original table bytes are
proprietary and are not embedded or distributed. A faithful portable path
requires an authorized local source for those runtime inputs and regression
against corresponding captured output.

## Original draw-state probe

The isolated run `analysis/raw/qa-harness/mcr13-r86-laser-draw` used the
canonical reference, the prepared 0.9 m target, one purchased Laser pull,
`FUN_WEAPON_VISUAL_TRACE=1` and captures at ticks 504, 506, 508, 510, 512,
514, 516 and 518. The shim redirects the original call at `0x4244ce` to a
read-only call-through probe, recording the renderer context immediately before
`FUN_00437e70`; the actual original routine still runs. The manifest reports
captured status, verified hooks, race entry and restored profile. The ignored
`fun_weapon_visual.bin` has 28 complete records: four calls each at ticks
504–516 (two shots rendered in two views); no call was recorded at 518 after
the target hit. Its records are 16-byte headers (tick, two process pointers,
flag word) followed by `0x646` context bytes. Pointer values and proprietary
lookup data remain local and ignored.

At tick 510, all four records hold local vertices `(17,4,0)`, `(-17,4,0)`,
`(-17,-4,0)`, `(17,-4,0)`, and the captured palette index byte at context
`+0x1dc` is zero. The first view's first shot has 16.16 projected X values
`27598080, 25864760, 26272512, 28005832` and stored Y words `58, 67, 69, 60`
(context vertices start `+0x3c`, stride `0x1c`; X at vertex `+0x0c`, Y word at
`+0x18`). These are observed inputs to the original renderer, not native
output. They expose the native strip's missing quad geometry and provide a
runtime target for a future port. The original transform, clipping,
lookup-coordinate interpolation, blend and visibility remain to be recovered;
no pixel-parity claim follows from these records alone.

## Original before-and-after pixel capture and blend helper

The initial conclusions in this section were superseded for unoccluded scan
conversion by the direct comparison in the next section.

The isolated `mcr13-r87-laser-pixels` run uses the same purchased Laser and
prepared target, with `FUN_WEAPON_VISUAL_TRACE=1` and
`FUN_WEAPON_VISUAL_PIXELS=1`. The opt-in probe records each 640×220 RGB565
viewport immediately before and after the original draw, in ignored
`fun_weapon_visual_pixels.bin`. The manifest reports captured status, verified
hooks and profile restoration. Twenty paired draw calls at ticks 504, 508,
510, 514 and 516 changed 1,880 pixels in total (94 per call).

The portable `prepare_original_weapon_visual_lookup` follows the x86 1024-byte
table conversion and `blend_original_weapon_visual_pixel` follows the
RGB565 inner-pixel blend. Headless unit tests cover conversion boundaries and
transparent, opaque and mixed colors. The following local comparator tries
all 32 captured palette entries and alpha values 1..8 against each changed
pixel, invoking the actual C++ helper:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_weapon_blend_verify.cpp \
  build/core/libmcr_vehicle_render_data.a build/core/libmcr_core.a -o /tmp/mcr-blend-verify
/tmp/mcr-blend-verify \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual_pixels.bin
```

It reports `records=20 changed_pixels=1880 unexplained=0`. This is an
existential blend check: it does not establish which table index, alpha or
palette entry the original used for any pixel. The table index interpolation,
quad projection, clipping and visibility still need reconstruction and direct
pixel comparison. The helper is not yet connected to the native beam; the
existing beam remains an explicitly inaccurate placeholder.

## Captured unoccluded quad scan conversion

The native integration status in this section is superseded by the final
section, which records the later viewer change.

For the pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
inspection of `FUN_00438020` (RVA `0x38020`, instructions
`0x438020..0x4386a4`) identifies edge stepping in 16.16 X and integer U/V,
with signed division truncating toward zero. The four local vertex texture
coordinates are `(0x3fff,0)`, `(0,0)`, `(0,0x0fff)`, `(0x3fff,0x0fff)`.
A span packs U and V into a 32-bit accumulator and indexes the converted
lookup tables using `((packed >> 2) & 0x3fc0) | (packed >> 24)`.
The implementation covers the bounded convex, unoccluded path only.

The portable scan converter was given each captured draw's original projected
vertices, original before-draw viewport, and lookup table bytes
read locally from the pinned executable at file offsets `0x6404c` and
`0x6444c`. It reproduces the entire after-draw viewport for all 20 captured
calls. The comparator now derives the projected vertices from the original
captured floating-point matrix and screen origin and generates both palettes:
`records=20 basis_coefficients=320 palette_entries=1280 coefficients=240
vertex_mismatches=0 changed_pixels=1880 mismatches=0`. This comparison checks
unchanged pixels too. The test is reproducible with the ignored r87 capture:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
c++ -std=c++20 -I include analysis/qa_harness/fun_weapon_quad_verify.cpp \
  build/core/libmcr_vehicle_render_data.a build/core/libmcr_core.a -o /tmp/mcr-quad-verify
/tmp/mcr-quad-verify \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual_pixels.bin \
  original/asphalt-duell/AsphaltDuell.exe
```

The comparator now uses the hash-pinned executable loader and rejects a different
executable. The captures cover two shots in two views of one prepared Laser encounter;
they do not prove other angles, clipping, visibility runs, effects, or complete
native frame parity. Native transform construction and visibility are not recovered,
and the native game still uses the clearly inaccurate placeholder beam. The
new rasterizer is not yet integrated into that game path.

The original `FUN_00437eb0` (RVA `0x37eb0`, instructions
`0x437ec7..0x437f51`) multiplies each local vertex by the fixed-point matrix
at context `+0x19c`; the original caller supplies the screen origin stored at
`+0x0c` and `+0x10`. For these recorded, non-overflowing values, the resulting
absolute screen X is `(origin_x << 16) + dot(matrix_x, vertex) +
(matrix_x_translation << 8)`; screen Y is the corresponding origin minus the
matrix Y result, shifted right 16. The original `FUN_004255d0` (RVA `0x255d0`) converts each stored float to a
fixed coefficient by truncating `(value * 256 + 0.5)` toward zero. An
independent check of the 240 captured coefficients and 80 vertices reports
zero mismatches:

```sh
python3 analysis/qa_harness/fun_weapon_projection_verify.py \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual.bin
```

The portable `project_original_weapon_visual_vertex` applies the x86 low-word
integer transform and the screen origin. The C++ full-buffer comparator uses
that function and the existing `native_projection_coefficient_to_8_8` helper,
starting from the captured float matrix rather than the captured projected
vertices. The C++ unit test covers screen Y inversion; the 20 actual draws
cover the bounded matrix-to-viewport chain. This does not show that the native
game constructs the same matrix or screen origin, and it does not test
overflow, clipping or visibility.

The producer's `0x4120ed..0x41214b` computes direction-derived angles with
x87 `fpatan`, scales them by the pinned floats at `0x45c5e4` and `0x45c5fc`,
and stores 16-bit angle words; `0x42440a..0x42445c` converts those words back
to radians using the float at `0x45cfac`. The prepared horizontal shots' logged
direction is approximately `(-4.37114e-8, 1, 0)`, which yields yaw word 16383
under the candidate calculation. Multiplying the captured view basis by that
candidate Z rotation is within `5.26e-6` of each float coefficient across
all 20 captured matrices:

```sh
python3 analysis/qa_harness/fun_weapon_matrix_verify.py \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_proj_state.bin
```

This check requires the recorded shots to share a horizontal direction. It
compares float values with a tolerance, not exact x87 operations or original
angle-word instrumentation. Other directions, pitch, rotations, frame timing,
and native camera-basis construction remain unverified.

## Subtype-4 RGB565 palettes and pinned tables

The initializer `FUN_00437ae0` (RVA `0x37ae0`, `0x437b11..0x437b38`
and `0x437c00..0x437d82`) initializes two 32-entry RGB565 palettes. Both
start at white, targeting green `0x00ff00` and magenta `0xa000ff` respectively.
For entry `i`, `t = min(i + 5, 30)` and each 8-bit channel is the unsigned
integer quotient `(255 * (31 - t) + target * t) / 31`. The result is reduced
to the display channel widths and shifted into RGB565. The last seven entries
therefore repeat the same capped value; the endpoints are not pure target
colors. The implementation is portable and independent of game assets.

The 20 captured contexts contain 1,280 entries across both banks, all matching
`make_original_weapon_visual_palettes_rgb565`. The full-buffer comparator
generates the palette instead of reading the captured one, and still reports
zero vertex or pixel mismatches. This capture uses bank 0 for the Laser; bank 1
is verified as an initialized table, not as an observed different weapon draw.
The table loader `load_pinned_weapon_visual_lookup` reads both 1,024-byte
source tables from file offsets `0x6404c` and `0x6444c` only after validating
the canonical executable SHA-256. It does not write or distribute those bytes.
Neither the table loader nor the recovered palette is yet wired to the live
native weapon renderer. Transform construction, visibility and other display
pixel formats remain open.

The comparator also verifies `original_race_camera_matrix()` bit-for-bit
against all 16 float coefficients of the captured view basis at context `+0xc4`
for each of the 20 draws: 320 coefficients, zero mismatches. This validates the
native basis for this captured configuration; the comparator still uses the
captured composed shot matrix and screen origin, and it does not establish
other camera configurations or complete transform construction.

## Angle-word transform reconstruction

The original `FUN_00438760` (RVA `0x38760`, `0x438760..0x4387bc`)
initializes a matrix, applies axis 1, 0, then 2 rotations through
`FUN_004252c0`, composes the captured view basis using `FUN_00425560`,
and converts the first three rows with `FUN_004255d0`. The caller converts
unsigned 16-bit scene angle words to float radians using the pinned binary
constant `0x38c90fda`. Intermediate rotation and matrix outputs are stored as
float32. `compose_original_weapon_visual_transform` implements that sequence;
its general pitch and roll behavior remains unverified dynamically.

For the existing horizontal Laser capture, the comparator can start from
the recorded projectile direction and `original_race_camera_matrix` rather
than the original composed matrix. The bounded direction conversion in the
comparator is used only when all observed shots share the same finite,
nonvertical direction. All 240 composed coefficients and all resulting
vertices and viewport pixels match the original 20 draws. Example:

```sh
/tmp/mcr-quad-verify \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_weapon_visual_pixels.bin \
  original/asphalt-duell/AsphaltDuell.exe \
  analysis/raw/qa-harness/mcr13-r87-laser-pixels/qa-io/fun_proj_state.bin
```

This result still uses the original captured screen origin and prior buffer;
it does not establish arbitrary directions, pitch, camera states, occlusion, live
integration or full native frame parity. The isolated r91 attempt to sample a
second heading prepared participant 1 rather than the firing participant 0,
so its shot direction repeats the first capture and it is not counted as
independent heading coverage.

The corrected isolated `mcr13-r92-laser-heading-zero` run prepares the firing
car at a zero heading and buys the Laser. Its manifest records `captured`,
verified hooks, race entry and profile restoration. At tick 504 its first
shot direction is approximately `(0.99980724, 0, 0.01963369)`, distinct from
the first capture and with nonzero pitch. The original producer stores the
float32 `atan2(dz, hypot(dx,dy))` before multiplying by its negative angle
scale; the comparator now applies this path. For all 11 draw calls, the
reconstructed composed matrices (132 coefficients) and vertices match exactly.
Nine calls match every output pixel, while tick 514 records 7 and 8 have 37
and 41 extra native pixels respectively: all 78 were unchanged by the original
draw. The local C++ comparator intentionally exits nonzero on this mismatch.
This is consistent with original visibility suppressing pixels, but the
captured visibility runs were not recorded and the cause is not proven.
Screen origin and before-draw buffer are still taken from the original.
The runner retains all game-derived traces and images under ignored paths.

## Captured visibility rows for the pitched Laser

The integration status below is superseded by the final section.

The isolated `mcr13-r94-laser-visibility` run repeats the prepared pitched
Laser encounter. Its manifest reports `captured`, verified hooks, race entry
and profile restoration. The opt-in `FUN_WEAPON_VISUAL_VISIBILITY` probe
records the call's row pointers and up to 128 safely read bytes per pointed
row, with read lengths; it does not modify the draw. The original
`FUN_00438020` checks each row's signed 16-bit inclusive span endpoint and
code at `0x438433..0x43849d`, skipping spans whose code intersects mask 6
(or 4 when the caller flag byte is nonzero).

The captured rows contain code-4 spans over the previously extra pixels.
The C++ comparator expands the captured rows into a viewport visibility mask,
fails on incomplete relevant rows, and feeds it to the portable scan converter
without changing texture-coordinate stepping. With original captured screen
origins and prior buffers, generated palettes, the pinned local tables, and
the reconstructed shot transform, the result is `records=11
composed_coefficients=132 basis_coefficients=176 palette_entries=704
coefficients=132 vertex_mismatches=0 changed_pixels=872 mismatches=0`.
Without the mask, records 7 and 8 at tick 514 have 37 and 41 extra pixels;
the captured code-4 spans suppress precisely those pixels. Reproduce with:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_weapon_quad_verify.cpp \
  build/core/libmcr_vehicle_render_data.a build/core/libmcr_core.a -o /tmp/mcr-quad-verify
/tmp/mcr-quad-verify \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_weapon_visual_pixels.bin \
  original/asphalt-duell/AsphaltDuell.exe \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_proj_state.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_weapon_visibility.bin
```

The mask here comes from the original capture, not the native visibility map.
Native screen placement and visibility generation, other scenes, broader
orientation and full in-game frame parity remain unverified; the live native
Laser remains the approximate placeholder.

## Native quad integration and course visibility comparison

The world-41 original `mcr13-r94-laser-visibility` capture records camera
offset `(6430, 2420)` at tick 514. Supplying that offset, the captured
quad bounds, and the local world-41 visibility resource to the native course
run builder matches original visibility decisions at all 408 tested locations
for each of draw records 7 and 8. `FUN_00438020` selects the first run whose
right endpoint is greater than or equal to X (`0x438433..0x438449`), while
the existing native sprite helper uses a half-open endpoint. The new
`native_weapon_pixel_visible` implements the weapon rule; using the sprite
rule disagreed at 15 and 17 positions respectively. Reproduction uses the
hash-pinned local DAT and the ignored captured files:

```sh
sha256sum extracted/asphalt-duell/datfile.dat
python3 - <<'PYCODE'
import struct
p = 'analysis/raw/qa-harness/mcr13-r94-laser-visibility/'
with open('extracted/asphalt-duell/datfile.dat', 'rb') as f:
    f.seek(41 * 8)
    offset, length = struct.unpack('<II', f.read(8))
    f.seek(offset)
    open(p + 'course41.bin', 'wb').write(f.read(length))
PYCODE
c++ -std=c++20 -I include analysis/qa_harness/fun_weapon_native_visibility_verify.cpp \
  build/core/libmcr_vehicle_render_data.a build/core/libmcr_core.a -o /tmp/mcr-native-vis
/tmp/mcr-native-vis \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/course41.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_weapon_visibility.bin 6430 2420
```

Expected DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`;
the standalone verifier does not check the hash. This checks two rows of
draw calls in one prepared encounter, not all cameras or courses.

The native viewer now composes the observed angle-word transform from shot
direction, uses the existing race world-to-screen placement, builds native
course runs, and renders the textured RGB565 quad using hash-pinned local
tables and generated palettes. It uses the previous approximation when the
local executable or the quad is unavailable. Native firing smoke on world 41
passed and produced actual tick 410 and 420 frames under ignored
`analysis/raw/qa-harness/mcr13-r95-laser-native-built/`. Those single-player
frames are not frame-aligned with the split-screen original and do not prove
pixel parity. The native screen-origin conversion, visibility beyond the two
checked draws, other orientations, clipping, draw order, and whole-frame
combat effects require original/native comparisons.

A separate bounded screen-origin check invokes the actual native
`project_original_race_world_point` with the world-41 payload metadata,
recorded projectile positions and recorded camera offsets. Each of the 10
top-view draw origins in the r94 capture matches one of the two recorded shot
positions for the same tick (`records=10 mismatches=0`). The check excludes
record 2, which belongs to the other split-screen view and has a different
camera, and does not establish other shots or cameras:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_weapon_screen_origin_verify.cpp \
  build/core/libmcr_vehicle_render_data.a build/core/libmcr_core.a -o /tmp/mcr-origin
/tmp/mcr-origin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/course41.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/fun_proj_state.bin \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io/telemetry.bin
```

## Deathmatch elimination banner timing

The isolated original run `mcr13-r97-bonus-original` repeated the world-41
prepared-target encounter with a purchased Laser and a prepared second round.
Its manifest reports captured status, verified hooks, race entry and restored
profile. A read-only `FUN_BONUS_TRACE=1` probe sampled both participants'
event slots after each update. P0's first damage at tick 518 did not start the
slot-1 banner. At credited elimination tick 596, its combo becomes 1 and its
timer becomes 180; at tick 600 the timer is 176, and it reaches zero at 776.
The original continues decrementing negative timer values; native display
state saturates at zero and resets the combo on the next credited elimination.
A check of the ignored capture is reproducible with:

```sh
python3 analysis/qa_harness/fun_bonus_verify.py \
  analysis/raw/qa-harness/mcr13-r97-bonus-original/qa-io/fun_bonus.bin
```

Static evidence for the hash-pinned executable: the credited non-self
destruction path calls `FUN_0040eb50` with event 1 at `0x4205bc..0x4205d7`.
In Deathmatch, `0x40ebf6..0x40ec54` increments the score, resets the event
combo if its timer is nonpositive, sets the timer to `3 * rate / 2`, and
increments the combo. The HUD reads slot-1 timer `+0x9cc`, combo `+0x9a8`,
and sprite `+0x2c0` at `0x43d5db..0x43d67e`; initializer `0x43b53a..0x43b53f`
loads DAT 236 into `+0x2c0`. The earlier note identifying `+0x2bc` was
incorrect. General mode rules, repeated kills and x87/clock edge cases are
not proven by this single observed elimination.

`FunModeSession` now owns an attacker-specific 180-tick display state for
credited non-self Deathmatch eliminations, refreshes the combo during the
window, and exposes it to the existing HUD. Headless regression checks timer,
combo, expiry and self-destruction behavior. The native controlled-target run
`mcr13-r97-target-native` logs elimination at tick 494 and respawn at 614; its
frame 498 visibly shows `Attack Bonus!`, score 1 and the fireball. Original
frame 600 is also four tick labels after elimination. Their viewports, target
appearances and frame clocks differ, so these are event-aligned visual
observations, not pixel-aligned parity evidence.

## Disruptor subtype-4 rendering (round 98)

The pinned executable SHA-256 is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. In the existing tick-510 manager snapshot, the 20-byte presentation descriptor at `manager + 0x230 + 8 * 20` has resource `0xffff`, subtype 4 and selector byte 1 at descriptor `+0x10`; the Laser's corresponding selector is 0. The type-4 producer copies that byte at `0x41214f..0x412155` to the scene record, and the renderer selects the palette from it. This identifies a candidate shared path; it does not alone prove a visible original shot.

An isolated `mcr13-r98-disruptor-visual` run bought the Disruptor for model 3 in world-41 two-player Deathmatch and fired on ticks 500–505. Its manifest reports `captured`, verified hooks, race entry and restored profile. The read-only original draw probe captured 16 calls at ticks 504, 508, 510 and 514, all with palette selector 1. The screenshot at tick 510 shows two magenta streaks. Captures retain the real original rasterizer and use no prepared position or projectile. Reproduce with:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r98-disruptor-visual --drivers 2 --buy weapon:5 --model 3 \
  --world 41 --p0-key 500:506:0x40 --end-tick 570 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim FUN_WEAPON_VISUAL_TRACE=1 --shim FUN_WEAPON_VISUAL_PIXELS=1 \
  --shim FUN_WEAPON_VISUAL_VISIBILITY=1 --shim FUN_CAPTURE=504 \
  --shim FUN_CAPTURE=508 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=514 \
  --keep-frames --iso /mnt/asphalt
```

Using original captured origins, prior buffers and visibility rows, the portable quad comparison reports `records=16 composed_coefficients=192 basis_coefficients=256 palette_entries=1024 coefficients=192 vertex_mismatches=0 changed_pixels=1504 mismatches=0`. The recorded projectile directions and native camera basis build the transform, and both generated palette banks match the captured contexts. This is a draw-level comparison, not a full-frame or independently reconstructed visibility comparison:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_weapon_quad_verify.cpp \
  build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-r98-quad-verify
/tmp/mcr-r98-quad-verify \
  analysis/raw/qa-harness/mcr13-r98-disruptor-visual/qa-io/fun_weapon_visual.bin \
  analysis/raw/qa-harness/mcr13-r98-disruptor-visual/qa-io/fun_weapon_visual_pixels.bin \
  original/asphalt-duell/AsphaltDuell.exe \
  analysis/raw/qa-harness/mcr13-r98-disruptor-visual/qa-io/fun_proj_state.bin \
  analysis/raw/qa-harness/mcr13-r98-disruptor-visual/qa-io/fun_weapon_visibility.bin
```

The native viewer now selects the same quad and palette for weapon ID 8; a headless test checks the Laser/Disruptor selection and excludes other IDs. Without the pinned lookup tables, the existing white-marker fallback remains for Disruptor. The native `--mode capture --disruptor-fixture --track-count 1` frontend smoke passed and its tick-410 frame shows two magenta streaks. That is a single-player Capture fixture with a different model, while the original is two-player Deathmatch, so the in-game images are illustrative and do not establish pixel parity. Full-scene draw order, independent visibility, other orientations and projectile subtypes remain open.

## Plasma sprite presentation (round 99)

The hash-pinned executable `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` selects subtype 1 for the captured Plasma (weapon ID 2). At `0x411fa3..0x41202f` the original divides the signed shot lifetime by the descriptor's positive divisor, takes the remainder modulo its frame count, selects the scene sprite by descriptor index and writes the frame byte. For Plasma the captured descriptor is sprite slot 1, subtype 1, frame count 1 and divisor 4, so every nonnegative lifetime selects frame 0.

The isolated `mcr13-r99-plasma-visual-b` run purchased Plasma on model 3 in world-41 Deathmatch, fired during ticks 500–505 and recorded the unmodified race. The manifest reports `captured`, verified hooks, race entry and restored profile. At tick 510, the live projectile is ID 2 with lifetime 473; the scene lookup maps DAT 357 effect 21 to sprite slot 1, type 1. The hash-pinned DAT (`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`) has effect 21's single BM15 frame at resource-relative offset 52048, sized 50×33 with anchor (-25,-9). Most of that rectangle is transparent; the visible sprite in the original tick-510 frame is a small blue-white projectile. Reproduce the run with:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r99-plasma-visual-b --drivers 2 --buy weapon:4 --model 3 \
  --world 41 --p0-key 500:506:0x40 --end-tick 570 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim SCENE_DUMP=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=508 \
  --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=514 --shim FUN_CAPTURE=520 \
  --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_plasma_visual_verify.py \
  analysis/raw/qa-harness/mcr13-r99-plasma-visual-b/qa-io
```

The verifier reports `weapon=2 lifetime=473 subtype=1 effect=21 slot=1 frame=0`. The native viewer loads this bank from local DAT 357 and composites frame 0 for Plasma, retaining the white marker fallback if it cannot load the bank. The asset-dependent BM15 test checks the bank dimensions and anchor, and the native Capture fixture passed and produced a blue-white projectile at tick 410. The original uses two-player split screen and a different vehicle and mode, so the original/native screenshots are illustrative; they do not establish pixel equality. Original sprite draw output, layer occlusion and ordering, other views, impacts and other subtype-1 weapons remain unverified. The local frame, scene dumps and assets stay ignored.

## Quantumtorpedo sprite animation (round 100)

On canonical `AsphaltDuell.exe` SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, the subtype-1 producer at `0x411fa3..0x41202f` divides the signed projectile lifetime by the descriptor divisor, divides that quotient by the frame count and writes the remainder into the type-1 scene record's frame byte. In the captured weapon-7 descriptor, sprite slot is 3, subtype 1, frame count 6 and divisor 6.

The isolated original run `mcr13-r100-quantum-visual` purchased Quantumtorpedo for model 5, fired during ticks 500–505 on world 41, and used no projectile or position preparation. The manifest reports captured status, verified hooks, race entry and profile restoration. A read-only scene dump records the scene's 28-byte type-1 entries and the projectile manager, allowing position pointers to associate a scene entry with a shot. Captures at ticks 504, 510, 516, 522, 528, 534 and 540 contain lifetimes 719, 713, 707, 701, 695, 689 and 683 and observed frame bytes 5, 4, 3, 2, 1, 0 and 5. The scene lookup maps DAT 357 effect 23 to sprite slot 3, type 1. The local canonical DAT SHA-256 is `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`; its effect-23 BM15 bank begins at resource-relative offset 55695 and has six frames, the first 44×44 at (-22,-22). Reproduce with:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r100-quantum-visual --drivers 2 --buy weapon:9 --model 5 \
  --world 41 --p0-key 500:506:0x40 --end-tick 580 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim SCENE_DUMP=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 \
  --shim FUN_CAPTURE=516 --shim FUN_CAPTURE=522 --shim FUN_CAPTURE=528 \
  --shim FUN_CAPTURE=534 --shim FUN_CAPTURE=540 --shim FUN_CAPTURE=546 \
  --keep-frames --iso /mnt/asphalt
python3 analysis/qa_harness/fun_quantum_visual_verify.py \
  analysis/raw/qa-harness/mcr13-r100-quantum-visual/qa-io
```

The verifier checks nine captured scene entries, including all six frame values, and fails on missing or inconsistent records. Native now loads the local effect-23 bank and chooses `(lifetime / 6) % 6` for nonnegative lifetimes; a headless test covers the observed sequence and wrap boundary and the asset-gated BM15 test checks the bank. A native Capture fixture and original Deathmatch screenshots show the projectile in-game. Their camera layouts and game states differ; frame output, occlusion, depth ordering, exact update-to-render alignment and full-scene parity remain unverified. The sprite has a white-marker fallback without the local bank. Raw captures and assets stay ignored.

## Weapon sprite compositing and visibility (round 101)

On canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, the type-1 scene path at `0x423ef7..0x423f66` projects the selected sprite, builds course visibility runs and calls `FUN_00401120`. At `0x401123..0x40114b` the blitter chooses mask 6 for layer byte 0, mask 4 for other nonzero values, and mask 0 for byte `0xff`; `0x4011d8..0x4011ea` skips runs whose code intersects that mask. Native Plasma and Quantumtorpedo previously composited their sprites without course visibility. They now use native course runs and the original sprite span gate; headless regression covers the two masks, the bypass and alpha blending. Other sprites still use their existing compositors.

The isolated `mcr13-r101-sprite-pixels` original run purchased Quantumtorpedo for model 5 and fired it on world 41 with no prepared projectile or pose. Its manifest reports `captured`, verified hooks, race entry and restored profile. An opt-in call-through probe captured the type-1 sprite object and viewport immediately before and after the unchanged original blitter. The independent native compositor, supplied the captured original background, screen position and frame plus the local canonical effect-23 bank, matches all **15** recorded draws: **17,668** changed pixels and **0** mismatching pixels. These observations do not prove course-visibility parity: the comparator intentionally supplies no visibility mask, and the captured draw cases do not distinguish it. Native course visibility and full-scene order remain separately unverified for these weapons. No proprietary inputs or raw captures are tracked.

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r101-sprite-pixels --drivers 2 --buy weapon:9 --model 5 \
  --world 41 --p0-key 500:506:0x40 --end-tick 560 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim SCENE_DUMP=1 --shim FUN_SPRITE_PIXELS=1 --shim FUN_CAPTURE=504 \
  --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --shim FUN_CAPTURE=522 \
  --shim FUN_CAPTURE=528 --shim FUN_CAPTURE=534 --shim FUN_CAPTURE=540 \
  --keep-frames --iso /mnt/asphalt
python3 - <<'PYCODE'
import struct
from pathlib import Path
p = Path('extracted/asphalt-duell/datfile.dat').read_bytes()
offset, length = struct.unpack_from('<II', p, 357 * 8)
Path('analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin').write_bytes(p[offset:offset + length])
PYCODE
c++ -std=c++20 -I include analysis/qa_harness/fun_sprite_pixels_verify.cpp \
  build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-r101-sprite-verify
/tmp/mcr-r101-sprite-verify \
  analysis/raw/qa-harness/mcr13-r101-sprite-pixels/qa-io/fun_sprite_pixels.bin \
  analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
```

The DAT must have canonical SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`; the standalone comparator does not check the hash. Its original input pointer and image buffers remain local. Original occluded shots, original-versus-native sprite screen placement, layer edge cases, other display formats and effects still require targeted comparisons.

## Original occluded Quantumtorpedo draws (round 102)

The isolated `mcr13-r102-quantum-occlusion` run purchased Quantumtorpedo on model 5 in world-41 two-player Deathmatch. P0's pose was prepared at tick 499 to `(5.482646, -1.539214, 0.04)` with zero heading; fire input was held at ticks 500–505. The projectile and original renderers were not modified. The manifest reports captured status, verified hooks, race entry and restored profile. Actual in-game frames at ticks 518 and 526 show the red projectile approaching and partly disappearing behind the barrier.

An opt-in read-only probe captures the original type-1 blitter's run counts and row spans as well as its original before/after viewport and sprite state. In nine captured draws, using those original spans with the native compositor gives `changed=10715 mismatches=0`; omitting the mask creates 295 extra pixels, 23 at tick 522 and 272 at tick 526. A separate native-path check builds course runs from the canonical world-41 resource with recorded camera coordinates and projects recorded projectile state using the native camera basis. Seven top-view calls match the original sprite screen origin and every output pixel, including both occluded calls (`native_records=7 native_mismatches=0 native_unmasked_mismatches=295`). Two final tick-559 draws have no projectile-state telemetry in the configured window and are explicitly skipped by that native-path check; they remain included in the original-span comparison. These are bounded draw-level results using original backgrounds, not whole-frame parity, general camera/track coverage or proof for other visibility layers.

Reproduce with the canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`:

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r102-quantum-occlusion --drivers 2 --buy weapon:9 --model 5 \
  --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-1539214,40000,0,1000000,0 \
  --pose-tick 499 --end-tick 550 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim FUN_PREPARE_CAR=0 --shim SCENE_DUMP=1 --shim FUN_SPRITE_PIXELS=1 \
  --shim FUN_SPRITE_VISIBILITY=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=508 \
  --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=514 --shim FUN_CAPTURE=518 \
  --shim FUN_CAPTURE=522 --shim FUN_CAPTURE=526 --keep-frames --iso /mnt/asphalt
python3 - <<'PYCODE'
from pathlib import Path
import struct
p = Path('extracted/asphalt-duell/datfile.dat').read_bytes()
out = Path('analysis/raw/qa-harness/mcr13-r102-quantum-occlusion')
for i in (41, 357):
    offset, length = struct.unpack_from('<II', p, i * 8)
    (out / f'dat{i}.bin').write_bytes(p[offset:offset + length])
PYCODE
c++ -std=c++20 -I include analysis/qa_harness/fun_sprite_pixels_verify.cpp \
  build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-r102-sprite-verify
/tmp/mcr-r102-sprite-verify \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/qa-io/fun_sprite_pixels.bin \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/dat357.bin \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/qa-io/fun_sprite_visibility.bin \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/dat41.bin \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/qa-io/telemetry.bin \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/qa-io/fun_proj_state.bin
```

The standalone verifier does not validate the asset hashes. Raw frames, spans and proprietary resources remain ignored local data. Original and native whole-frame screenshots for an equivalent occluded setup remain unavailable; the pixel comparison supplies original backgrounds and camera states to the native render helpers.

## Comparable original and native in-game barrier views (round 103)

The fixture timing and reproduction command in this historical section are superseded by round 104 below.

The original r102 run and a new native Capture fixture use model 5 on world 41. The native QA-only `MCR_QA_FUN_QUANTUM_OCCLUSION=1` preparation places the owner at tick 399 at `(5.482646, -1.539214, 0.04)`, yaw 0, forward `(1,0,0)` and zero XY velocity. This corresponds to r102's original preparation at tick 499. The fixture buys and fires Quantumtorpedo using the existing native input and gameplay path. Its smoke assertion requires the explicit pose-preparation log; the isolated run completed with `quantum_fire=passed@400`.

For visual inspection only, original full-frame ticks 518 and 526 were cropped to `(0,20,640,240)`, its upper split-screen view; native ticks 414 and 422 were cropped to `(0,120,640,340)`, the corresponding center of its single-player view. The frames were selected by the visible projectile position and barrier approach; the 104-tick difference is an observed visual alignment, not proof of complete simulation or frame-clock equivalence. Both image pairs are directly cropped gameplay captures without compositing or altered pixels. The Original Deathmatch has a second player and other scene elements while Native is a single-player Capture fixture. HUD and camera layout differ.

At the later pair, the projectile is visibly partly occluded by the same barrier in both images. **They are not pixel-identical**: in the 30×30 crop `(400,120,430,150)` of these 640×220 view crops, 438 of 900 RGB pixels differ (mean absolute channel difference 7.965 on an 8-bit scale). The full 640×220 crop differs at 22,894 pixels, including participants and HUD. For red-dominant pixels (`R > 130`, `R > 1.5G`, `R > 1.5B`) in that area, the red-intensity-weighted X centroid is 414.092 in the original and 414.944 in native, about 0.85 pixels farther right. This thresholded measurement does not establish whether timing, camera, projectile position, masking or compositing caused the difference. The earlier pair has additional camera/background displacement. This is an actual in-game comparison that exposes remaining rendering and state differences, not proof of full-scene parity. The r102 draw-level comparisons remain independently bounded to original camera, background and recorded state.

Reproduce the native run and crops:

```sh
MCR_QA_FUN_QUANTUM_OCCLUSION=1 MCR_QA_EVIDENCE_TICKS=414,418,422 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode capture --quantum-fixture --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r103-quantum-verified --timeout 120
python3 - <<'PYCODE'
from pathlib import Path
from PIL import Image
orig = Path('analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/qa-io/frames_full')
native = Path('analysis/raw/qa-harness/mcr13-r103-quantum-verified')
out = Path('analysis/raw/qa-harness/mcr13-r103-quantum-comparison')
out.mkdir(exist_ok=True)
for original_tick, native_tick in ((518,414), (522,418), (526,422)):
    Image.open(orig / f'frame_full_{original_tick:06d}.ppm').crop((0,20,640,240)).save(out / f'original-tick-{original_tick}-upper-view.png')
    Image.open(native / f'capture-track-0-tick-{native_tick}.png').crop((0,120,640,340)).save(out / f'native-tick-{native_tick}-verified-view.png')
PYCODE
```

The captures and cropped images remain ignored local files. Future work must establish exact state, viewport, participant, rendering and frame-timing equivalence before using full-frame pixel identity as an acceptance claim.

## Aligned gameplay projectile comparison (round 104)

The earlier 438-pixel screenshot difference was investigated using capture-time native state. The original prepared the car at tick 499 and its first Quantumtorpedo shot appears at tick 504, while the r103 fixture prepared at 399 and fired at 400. The car was therefore four updates further into its fall when the original shot launched. With matching lifetime 697, the original tick-526 projectile was `(5.912374019622803, -1.539214015007019, 0.029999999329447746)`, while the old native tick-422 projectile was `(5.913082599639893, -1.539214015007019, 0.029999999329447746)`. Thus the earlier selected screenshot pair did not have equivalent projectile state; its red-pixel offset does not establish a renderer defect.

The QA-only native fixture now fires at tick 404, preserving the four-update preparation-to-shot interval. Its capture callback records the vehicle, active projectile, lifetime, screen origin and camera for each requested frame. The isolated smoke run `mcr13-r104-quantum-timing` passed its explicit pose and `quantum_fire=passed@404` checks. The independent comparator reads these traces and the original r102 projectile/telemetry files; for each pair it requires bit-identical float32 projectile XYZ, identical lifetime, and camera X equality with the 120-pixel vertical viewport offset. It then compares 30×30 actual gameplay regions centered at the recorded projectile screen positions, converting both 8-bit PNG/PPM screenshots back to the game's RGB565 format:

```text
original=518 native=418 lifetime=705 screen=391,123 pixels565_mismatched=0/900 max_rgb8_delta=1
original=522 native=422 lifetime=701 screen=403,130 pixels565_mismatched=0/900 max_rgb8_delta=1
original=526 native=426 lifetime=697 screen=415,135 pixels565_mismatched=0/900 max_rgb8_delta=1
```

The 8-bit conversions still differ by at most one channel level in these regions. The full 640×220 tick-526/426 view crop has 3,802 differing RGB565 pixels, including the extra original player and HUD; no full-frame parity claim is justified. The matching regions cover one prepared shot and a single barrier, including partial occlusion, not other projectiles, targets, scenes, camera modes or layer flags.

```sh
MCR_QA_FUN_QUANTUM_OCCLUSION=1 MCR_QA_EVIDENCE_TICKS=404,408,414,418,422,426,430 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode capture --quantum-fixture --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r104-quantum-timing --timeout 120
python3 analysis/qa_harness/fun_quantum_gameplay_compare.py \
  analysis/raw/qa-harness/mcr13-r102-quantum-occlusion/qa-io \
  analysis/raw/qa-harness/mcr13-r104-quantum-timing
```

Original full-frame `(0,20,640,240)` and native `(0,120,640,340)` crops are displayed on the PR. Captures and traces remain ignored local data.

## Aligned Laser gameplay and first-frame ordering (round 105)

The ignored original run `mcr13-r94-laser-visibility` purchased Laser in
world 41, model 0, prepared the car pose at tick 499, and fired at tick 500.
The native fixture prepares the same pose at tick 399 and fires at tick 400.
For original/native ticks 504/404, 508/408, 510/410, 514/414 and 516/416,
`fun_laser_gameplay_compare.py` checks both shot positions and directions as
identical float32 values, their lifetimes, and camera alignment after the
120-pixel difference between the two viewport layouts. In 61-by-41 regions
covering both shots, the RGB565 mismatch counts are respectively 194, 0, 0,
0 and 0 pixels. These are bounded projectile regions, not full-frame matches.
The original has a second participant and different HUD; the fixture pose is
prepared rather than a natural driving encounter.

At the first frame the original before/after draw captures show 57 pixels
changed by the second Laser draw whose native final values instead equal the
original values before that draw. The captured images show the resulting
missing portion over the car. The original renderer walks linked scene records
at `0x4244d3..0x4244d8` after the type-4 draw call at `0x4244ce`; the queue
sorting at `FUN_00424610` uses signed depth. Native currently composites all
Laser quads before `renderer.draw` draws the car. This is consistent with the
observed ordering discrepancy, but the full original car/projectile scene order
and a general replacement are not yet verified. Drawing every beam over the
car would not establish the correct ordering.

Recapture the original with local canonical media and readiness references:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r94-laser-repeat --drivers 2 --buy weapon:1 --model 0 \
  --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-1539214,40000,0,1000000,0 \
  --pose-tick 499 --end-tick 540 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim FUN_PREPARE_CAR=0 --shim FUN_WEAPON_VISUAL_TRACE=1 \
  --shim FUN_WEAPON_VISUAL_PIXELS=1 --shim FUN_WEAPON_VISUAL_VISIBILITY=1 \
  --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=508 --shim FUN_CAPTURE=510 \
  --shim FUN_CAPTURE=514 --shim FUN_CAPTURE=516 --keep-frames --iso /mnt/asphalt
```

Reproduce the native capture and comparison using the retained original run:

```sh
MCR_QA_FUN_LASER_OCCLUSION=1 MCR_QA_EVIDENCE_TICKS=404,408,410,414,416 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode deathmatch --laser-fixture --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r105-laser-aligned --timeout 120
python3 analysis/qa_harness/fun_laser_gameplay_compare.py \
  analysis/raw/qa-harness/mcr13-r94-laser-visibility/qa-io \
  analysis/raw/qa-harness/mcr13-r105-laser-aligned
```

Next, trace the original scene queue and car entries dynamically in several
orientations and overlapping configurations, then implement and test the
observed ordering. Full-frame parity and other weapon animations remain open.

## Original scene ordering and native first-frame correction (rounds 106–107)

The isolated `mcr13-r106-laser-scene-order` capture used the same prepared
pose, purchase and firing sequence as round 105. Its manifest records the
pinned executable/DAT hashes above, verified hooks, race entry, successful
capture and restored profile. An opt-in read-only hook at the original
subtype-4 draw walks the `scene+0x1ac04` list with bounded safe reads. The
three captured lists at tick 504 all contain, in order, Laser type 4 at depth
119004, player-0 type 0 at 119261, Laser type 4 at 120050, and player-1 type
0 at 127939. The player entries' renderer pointers equal their corresponding
scene object slots. Thus the original really interleaves these two Laser
draws with the local car for this frame; this is a runtime observation, not
just an inference from the image.

Static evidence from the same executable: `FUN_0040b9c0` selects the type-0
vehicle renderer at `0x40ba28..0x40ba35`, and at `0x40bada..0x40bb17` stores
three float32 source coordinates as `float(pos) - float(forward) * center`
using the model's float32 `+0x7dc` center. `FUN_00423910` projects the queue
source and stores signed depth; `FUN_00424610` compares signed depths at
`0x424702..0x424708` and `0x42481d..0x424825`, taking the later merge run
first on equal depth. `FUN_00423c50` dispatches the linked list at
`0x42410a..0x424125` and advances at `0x4244d3`.

Native sorts the available shot depths and composites subtype-4 quads before
or after the local car according to that projected depth. Post-car quads are
blended into the RGB565 scanline frame before its conversion to display color.
The scene-list probe is reproducible with the round-105 original command plus
`--shim FUN_SCENE_ORDER_TRACE=1`; validate the ignored capture with:

```sh
python3 analysis/qa_harness/fun_scene_order_compare.py \
  analysis/raw/qa-harness/mcr13-r106-laser-scene-order/qa-io/fun_scene_order.bin
```

For the five aligned round-105 frame pairs, the first 61×41 region now differs
in 132 RGB565 pixels, down from 194. All 57 pixels previously matching the
original's second-draw *before* buffer now match its *after* buffer. All 95
pixels changed by that original second draw match the final native RGB565
values in this region. The four
later regions remain exact in RGB565. Reproduce by running the round-105 native
command with `--capture-output analysis/raw/qa-harness/mcr13-r107-laser-order`
and passing that directory to `fun_laser_gameplay_compare.py`. The comparator
now fails if the previously hidden second-draw pixels recur.

These results cover one prepared car/shot pose, not general scene ordering.
Other vehicles, subtype-1 sprites, pickup/rear objects, equal-depth ties across
all object classes, alpha blending on other car colors, and full-frame parity
remain unverified. Of the remaining 132 differing pixels, 126 are unchanged between the original
pre-first-draw buffer and final frame and are all original RGB565 `0x2924`;
they visually lie under the car where its shadow appears. This identifies an
earlier-stage discrepancy; its exact original producer has not yet been
traced. The other six require separate analysis. None of this establishes
full pixel-perfect Laser or scene rendering.

## Original solid shadow and aligned Laser frames (rounds 108–110)

The seeded original profile explicitly sets realistic shadows off. In the
isolated `mcr13-r108-shadow` run, a read-only probe at the vehicle shadow
call observed renderer `+0x100 == 1` and course color `+0x120 == 0x787671`.
Its first attempted before/after buffer was the wrong target and changed zero
pixels; it is not evidence of shadow output. The corrected r109 probe reads
the call's actual target at renderer `+0x104/+0x108`, set by the caller at
`0x423dee..0x423df4`. Its manifest reports the pinned executable and DAT,
verified hooks, race entry and restored profile. In the first player-0
shadow call at tick 504, exactly 423 RGB565 pixels change, all to `0x2924`.
The next original call belongs to the other car. The runtime capture is
ignored locally and can be checked by:

```sh
python3 analysis/qa_harness/fun_shadow_capture_compare.py \
  analysis/raw/qa-harness/mcr13-r109-shadow/qa-io/fun_shadow_pixels.bin
```

The corrected capture uses the round-105 original command with
`--shim FUN_SHADOW_PIXELS=1`, and the probe snapshots the original target
before and after the unchanged call to `FUN_00413a10`. Static instructions
`0x4171cb..0x41726a` compute each RGB component of the course color divided
by three when mode equals 1; `0x4173ff..0x41749e` fill visible spans with
that packed color. `0x44c948..0x44c95f` load the color from course metadata
word 39, and `0x4235c5..0x4235db` pass it to the vehicle renderer. The
observed `0x787671` converts to `0x2924` in RGB565. For the other original
mode, the prior A1 evidence documents channel halving.

Native Fun races now pass the frontend's realistic-shadow setting into the
race viewer. With the setting off, the existing bounded visibility-masked
shadow polygon uses the original course-derived flat color; with it on, the
existing channel-halving path remains. Time Trial retains its forced
channel-halving setting. This corrects an earlier omission where Fun always
used the translucent path, irrespective of the setting.

In the state-aligned r110 native capture, all five 61×41 RGB565 regions around
both Laser shots match their original counterparts exactly, including the
first frame (0/2501 mismatches versus 194 before the scene-order and shadow
fixes). A larger first-frame 120×80 region containing the car, its shadow and
both beams also has 0/9600 RGB565 mismatches. The comparator now fails on any mismatch in those regions. Reproduce
with the round-105 native command using capture directory
`analysis/raw/qa-harness/mcr13-r110-shadow-aligned` and pass it to
`fun_laser_gameplay_compare.py`. This is one prepared pose and five sampled
frames. Other courses, shadow settings, cameras, moving cars, weapons, object
interactions and full-frame equality remain unverified; the two full scenes
still differ in participant count and HUD.

## State-aligned Disruptor gameplay frames (round 112)

A new isolated original run `mcr13-r112-disruptor-aligned` purchased the
Disruptor (garage weapon 5, runtime ID 8) for model 2 in two-player world-41
Deathmatch, prepared the same pose as round 105, and fired at tick 500. The
manifest records the pinned executable and DAT hashes stated above, verified
hooks, race entry, successful capture and restored profile. A native
single-player Capture fixture selected the same model, purchased the
Disruptor, prepared the same pose at tick 399 and fired at tick 404. It uses
the existing `MCR_QA_FUN_LASER_OCCLUSION` fixture switch for the common
weapon pose and diagnostics; it does not replace the Disruptor draw.

For original/native tick pairs 504/404, 508/408, 510/410, 514/414 and
516/416, the comparator verifies both projectile positions and directions
as identical float32 values, both lifetimes and camera alignment accounting
for the 120-pixel viewport offset. All five 61×41 regions containing the
shots have 0/2501 RGB565 mismatches. At 504/404, a larger 130×80 region
containing the model-2 car, its shadow and both Disruptor shots has 0/10400
mismatches. The full 640×220 view has 3276 RGB565 mismatches and includes
an original-only opponent and different mode HUD; this is not full-scene
parity. The experiment covers one prepared pose and sampled frames, not
all trajectories, target impacts, camera angles or modes.

Reproduce with local canonical media and readiness references:

```sh
python3 analysis/qa_harness/fun_purchase_contact_run.py \
  --name mcr13-r112-disruptor-aligned --drivers 2 --buy weapon:5 --model 2 \
  --world 41 --p0-key 500:506:0x40 --pose-um 5482646,-1539214,40000,0,1000000,0 \
  --pose-tick 499 --end-tick 540 --timeout 480 \
  --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a \
  --shim FUN_PREPARE_CAR=0 --shim FUN_WEAPON_VISUAL_TRACE=1 \
  --shim FUN_WEAPON_VISUAL_PIXELS=1 --shim FUN_SCENE_ORDER_TRACE=1 \
  --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=508 --shim FUN_CAPTURE=510 \
  --shim FUN_CAPTURE=514 --shim FUN_CAPTURE=516 --keep-frames --iso /mnt/asphalt
MCR_QA_FUN_LASER_OCCLUSION=1 MCR_QA_EVIDENCE_TICKS=404,408,410,414,416 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode capture --disruptor-fixture --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r112-disruptor-native --timeout 120
python3 analysis/qa_harness/fun_disruptor_gameplay_compare.py \
  analysis/raw/qa-harness/mcr13-r112-disruptor-aligned/qa-io \
  analysis/raw/qa-harness/mcr13-r112-disruptor-native
```

The captured original sorted scene list at tick 504 places the first
Disruptor at depth 119322, the local car at 119329, the second Disruptor at
120368 and the opponent at 127939. The comparator verifies the links, types,
car identities and depths. The seven-unit first-shot/car depth separation is
one observed state and does not verify equal-depth or other orientations.

The previous unprepared Disruptor capture and 16 individual original-buffer
comparisons remain independently documented in round 98. The new evidence
compares actual gameplay frames and does not expand the claim to other effects.

## Event-aligned Laser hit and elimination (round 113)

The existing pinned original `mcr13-r83-original-target` is a purchased
model-0 Laser in two-player world-41 Deathmatch with the second target's pose
prepared. Its target health changes 60 → 20 at tick 518 and 20 → −20 with the
target inactive at tick 596. A fresh native controlled-target fixture with
`MCR_QA_FUN_TARGET_DISTANCE=0.9` observes the same health transitions at ticks
414 and 494. The fixtures use different fire schedules, so the pairings are
relative to each event rather than one constant tick offset. The original
target is still settling at its first hit; the native target is stationary and
uses the local car's mesh and material. Their target appearance and pose are
therefore not identical.

At original tick 600 and native tick 498, four updates after the respective
eliminations, both target records have health −20 and inactive state. Their
XYZ coordinates agree within 1e-6 world units; the cameras match after the
120-pixel viewport offset. The original and native fireballs are nevertheless
visibly displaced: thresholded bright-pixel bounds are `(476,17)..(529,73)`
and `(485,13)..(538,69)` respectively. A 120×90 RGB565 region around the
fireball differs at 4013/10800 pixels; this includes any other scene/HUD
content in that region. The result is an observed visual discrepancy, not a
claim about its cause or a complete comparison of animation and occlusion.
The PR displays actual first-hit and four-tick-after-elimination frames; the
original and native full views differ in participant appearance and HUD.

Reproduce the native capture and the original-state check against the retained
original run:

```sh
MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_FUN_TARGET_DISTANCE=0.9 \
MCR_QA_EVIDENCE_TICKS=410,414,418,488,490,491,492,493,494,495,496,497,498,499,500,503,505 \
  xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 \
  --capture-output analysis/raw/qa-harness/mcr13-r113-impact-native --timeout 180
python3 analysis/qa_harness/fun_laser_impact_compare.py \
  analysis/raw/qa-harness/mcr13-r83-original-target/qa-io \
  analysis/raw/qa-harness/mcr13-r113-impact-native
```

`MCR_QA_FUN_CAPTURE_STATE` only writes diagnostic sidecars when capture is
already requested; it does not prepare, steer or move the cars. The original
purchase/preparation command is given in the controlled-target section above.
The follow-up below traces the original scene-record source and documents
the subsequent bounded native anchor correction.

## Original fireball source and native target anchor (rounds 114–116)

A follow-up original run with `SCENE_DUMP=1` captured type-1 source records
at ticks 596, 600 and 605. Its shim log reports verified canonical hooks,
race entry and a clean QA game finish. The outer wrapper was terminated
before writing its manifest; the isolated profile and Wine input DLL were
restored manually and their original hashes verified. Thus this trace has no
successful wrapper manifest. The local executable/DAT hashes were checked
against the pinned values above, the health transition and camera agree with
the completed r83 capture, and the 80×70 fireball region at tick 600 is
identical in RGB565 between r83 and the partial r115 capture.

The original type-1 fireball source at ticks 596/600/605 is
`(5.48264599, -1.58565247, 0)` and selects frames 0/1/2. At tick 600 its
projected queue point is `(6750,2539)`; the target physics position is
approximately `(5.482646, -1.539214, 0)`. The original manager entry's signed
attachment byte is −1, so this captured effect is a stored world source.
Static x86 explains the relationship: `0x420507..0x420525` identifies each
car in `FUN_004201b0`, `0x42056e..0x42059d` passes that car's `+0xb68`
render-position field into `FUN_00407850`, and `0x407909..0x407919` copies
its three float32 coordinates to an effect entry. `FUN_00407a70` submits an
unattached entry's position and frame at `0x407b02..0x407b10`. The car
render-position field is constructed at `0x40bada..0x40bb17` from its pose
and model center. These observations apply to the captured destruction path;
other effect producers and moving target state require independent checks.

The stationary native QA target now uses that render-position anchor for its
fireball. At four updates after elimination, the original/native thresholded
bright-pixel bounds both equal `(476,17)..(529,73)`, and the 120×90 region's
RGB565 mismatch count falls from 4013 to 684. At nine updates, the corresponding
bounds both equal `(475,17)..(530,74)`; the 80×70 fireball region still has
420/5600 RGB565 mismatches. At four updates the same 80×70 region has 406/5600
mismatches. These remaining differences include color/blending or other scene
content; their causes are not established. Full-scene equality, moving targets,
visibility, other models and the complete effect sequence remain open.

Reproduce the native run with the round-113 command, substituting
`analysis/raw/qa-harness/mcr13-r116-impact-native` for the capture directory.
Then validate the event-relative comparison and optional original source trace:

```sh
python3 analysis/qa_harness/fun_laser_impact_compare.py \
  analysis/raw/qa-harness/mcr13-r83-original-target/qa-io \
  analysis/raw/qa-harness/mcr13-r116-impact-native \
  --scene-source analysis/raw/qa-harness/mcr13-r115-laser-impact/qa-io/scene_sprite_sources_000600.bin
```

The original trace used the controlled-target command in the earlier section,
with `--shim SCENE_DUMP=1` and captures at 510, 514, 518, 590, 595, 596,
600 and 605. The opt-in shim records type-1 source XYZ with bounded safe reads;
its files stay ignored. The original r83/native first-hit image is unchanged
byte-for-byte by this anchor correction.

## Isolated fireball draws and nearby effects (round 117)

**Observed:** a completed isolated run `mcr13-r117-fireball-draw` captured the original RGB565 framebuffer immediately before and after each selected `FUN_00401120` sprite draw, with its frame, position and visibility spans. The runner verified the pinned executable (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`), entered the race, exited successfully and restored the profile. For both views at tick 600 (fire frame 1, 90×96) and tick 605 (frame 2, 70×68), the native weapon sprite compositor reproduced every framebuffer pixel with the original background and spans: four draws changed 10,977 pixels, with zero mismatches. The unmasked compositor also matched these particular draws. The viewer's separate BM15 blending loop uses the same alpha and RGB565 arithmetic, but was not directly invoked by this isolated check. Subsequent inspection found first-view origins `(150,19)` and `(165,30)`, rather than the target-fireball position around x=500 in the r83/r115 comparison. The selector fingerprinted the sprite dimensions and animation frame, not its scene source; these draws cannot be attributed to the target elimination. Their bank and pixel match remain valid for the captured backgrounds. This does not establish full-scene, all-frame, depth, or visibility parity.

The earlier r115 scene queue at tick 600 also contains twelve type-1 sprites with distinct frame indices and source pointers into the target car's presentation data, near the fireball. Static code at `0x40bc6f..0x40be24` traverses a car-local ring and submits type-1 sprites; the low-health renderer was absent from native at that point; see round 123 below. These observations identify a strong candidate for some full-scene differences, but their individual pixel contributions have not yet been isolated. Other effects, ordering and background differences remain possible.

Reproduce using local canonical data (the runner keeps all captures ignored):

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r117-fireball-draw --drivers 2 --buy weapon:1 --model 0 --world 41 --p0-key 500:506:0x40 --p0-key 578:584:0x40 --pose-um 5482646,-1539214,40000,1570796,0,1000000 --pose-tick 499 --end-tick 620 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim FUN_PREPARE_CAR=1 --shim FUN_PREPARE_FRONT_TICK=576 --shim FUN_PREPARE_FRONT_CAR=0 --shim FUN_PREPARE_FRONT_ID=4 --shim FUN_FIREBALL_PIXELS=1 --shim FUN_SPRITE_VISIBILITY=1 --shim FUN_CAPTURE=600 --shim FUN_CAPTURE=605 --keep-frames --iso /mnt/asphalt
c++ -std=c++20 -I include analysis/qa_harness/fun_fireball_pixels_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-fireball-pixels-verify
/tmp/mcr-fireball-pixels-verify analysis/raw/qa-harness/mcr13-r117-fireball-draw/qa-io/fun_fireball_pixels.bin analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin analysis/raw/qa-harness/mcr13-r117-fireball-draw/qa-io/fun_fireball_visibility.bin
```

## Original car-local sprite draw capture (round 118)

The completed isolated `mcr13-r118-car-effect-draw` run used the same prepared combat setup and captured the framebuffer immediately before and after original type-1 blits whose scene-record source points into P1's car-local presentation array (`+0x30c..+0x443`). Object identity was resolved from the live scene queue, not an allocation address. The manifest reports verified hooks, race entry, exit 0 and profile restoration. At the pending tick label 600, each view contains 12 such calls with frame indices 1 through 12. In each view those calls change 1,925 pixel instances, spanning 683 distinct framebuffer coordinates. The before/after buffers visibly show a gray-white plume building above the red target. These are observed original draws; native does not yet reproduce this car-local particle ring.

The sprite bank is in the canonical DAT 357 resource at relative offset 113592: it has 13 frames, from 22×16 to 46×29. At frame 10, its 40×29 color indices and packed alpha bytes match the independently captured r115 original sprite maps byte-for-byte. The original low-health update at `0x40b6b3..0x40b7cf` decrements and reloads the emission countdown, wraps the ring index with signed `idiv 26`, initializes a 28-byte entry and consumes two cosmetic RNG values. `0x40bc6f..0x40be24` traverses the ring and submits sprite entries. The update-to-render timing, particle interpolation, complete lifecycle and general-car integration still require reconstruction and dynamic verification.

**Capture limitation:** r118 synchronously records approximately 13 MB inside the renderer. Although its combat telemetry shows the same elimination, its saved tick-600 full-screen frame shows the plume and target rather than the fireball shown in the r83/r115 tick-600 frame. The render/presentation timing is therefore not equivalent to the earlier aligned comparison. A spatial overlap of effect-draw coordinates with differences from another run does not establish pixel attribution or parity. The trace verifies the isolated draws only; it must not be used as a pixel-aligned full-scene comparison.

Reproduce by using the round-117 original command with run name `mcr13-r118-car-effect-draw`, replacing `FUN_FIREBALL_PIXELS=1`, `FUN_SPRITE_VISIBILITY=1` and both captures with `--shim FUN_CAR_EFFECT_PIXELS=1 --shim FUN_CAPTURE=600`, then run:

```sh
python3 analysis/qa_harness/fun_car_effect_pixels_check.py \
  analysis/raw/qa-harness/mcr13-r118-car-effect-draw/qa-io/fun_car_effect_pixels.bin
```

## Original low-health plume position (round 119)

On pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, `FUN_0040b9c0` (RVA `0xb9c0`) computes a position for each active 28-byte car-local particle at `0x40bc8f..0x40bd87`. It interpolates 24 float32 source-history points, newest at car `+0x448`, with `phase = float32(age * 23 / ((tick_rate / 30) * frame_count))`. The x87 truncation helper at `0x451f30` selects adjacent history entries. After float32 stores of phase, fraction, inverse and interpolated position, the routine adds `age / tick_rate * velocity + offset` and stores the result at car `+0x30c + 12*slot`. It publishes frame `(uint8_t)age / (tick_rate / 30)` at `0x40bdf7..0x40be21`. The renderer does this for active ring entries even when the car is inactive (`0x40b9f4..0x40b9fc`).

The producer at `0x409491..0x409508` shifts 23 prior three-float history points and inserts a transformed source as the newest point. The particle finalizer at `0x40b81e..0x40b857` increments each active signed 16-bit age and clears the active byte when `age / (tick_rate / 30) >= frame_count`. Emission uses the two random draws and ring initialization described in round 118.

**Observed:** completed isolated run `mcr13-r119-car-effect-state` reports verified hooks, race entry, exit 0 and profile restoration. At 120 Hz with 13 frames, P1's health falls 60→20 at tick 518; post-step snapshots show emissions at ticks 519, 523, …, 595, with newly emitted age 1. Elimination occurs at tick 596 and emission stops, while existing particles continue aging: 13 active at 596, 12 at 600 and 5 at 629. Ten render snapshots from ticks 520..629 contain 93 active particles. `original_low_health_particle_position` reproduces all 279 captured float32 coordinates bit-for-bit with the captured age, 24-point history, offset and velocity. Asset-free regression cases retain three original samples. This is a bounded position calculation check with captured inputs, not native emission, history, draw-order, visibility or full-frame parity.

Reproduce with the round-118 original command, replacing `FUN_CAR_EFFECT_PIXELS=1` and capture options with `--shim FUN_CAR_EFFECT_STATE=1 --shim FUN_COSMETIC_RNG_TRACE=1` and `--shim FUN_CAPTURE=` values 520, 540, 560, 580, 590, 595, 600, 605 and 610 (the runner also captures its final frame). Then:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_car_effect_state_verify.cpp -o /tmp/mcr-car-effect-state-verify
/tmp/mcr-car-effect-state-verify analysis/raw/qa-harness/mcr13-r119-car-effect-state/qa-io/fun_car_effect_render_state.bin
ctest --preset dev -R '^fun-low-health-latch$' --output-on-failure
```

## Native plume ring state (round 120)

The original r119 post-step trace also permits a bounded reconstruction of the 26-slot plume ring in `FUN_0040b460` (RVA `0xb460`, pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`). At `0x40b6b3..0x40b7cf`, the alive, latched branch decrements its countdown, wraps the cursor modulo 26, clears an entry and draws two values from `FUN_0044fcb0`. At `0x40b790..0x40b7ab`, each draw becomes `float32((float(draw) / 32767.0f - 0.5f) / 5.8f)` using x87 intermediates; z velocity is `0.2f`. At `0x40b81e..0x40b857`, all active entries age even after the car dies and deactivate once `age / (tick_rate / 30) >= frame_count`.

`FunLowHealthLatch` now keeps the ring alongside the existing shared cosmetic RNG draws. At 120 Hz it uses the captured 13-frame bank; callers without a cosmetic RNG retain the emission and age state but explicitly mark velocity unknown. This is integrated wherever the native latch ticks, but is not yet passed to the renderer. Its fixed timing and 13-frame assumption have not been verified for alternate tick rates or sprite banks.

**Observed:** initialized before the first plume emission with captured cosmetic state `0xa2974c77`, native ring state matches every r119 post-step snapshot from ticks 510 through 629: cursor, countdown, latch, each slot's active flag and age, and all active velocity float32 bits have zero mismatches. This includes 20 emissions and the post-elimination fade. The two projectile impact draws at tick 596 are outside this ring comparison; the original shared RNG has other consumers, and full interleaving remains open. The input snapshot is ignored local QA data; the committed headless test retains the first original velocity, RNG transition, emission timing and post-death count.

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_car_effect_ring_verify.cpp -o /tmp/mcr-car-effect-ring-verify
/tmp/mcr-car-effect-ring-verify analysis/raw/qa-harness/mcr13-r119-car-effect-state/qa-io/fun_car_effect_step_state.bin
ctest --preset dev -R '^fun-low-health-latch$' --output-on-failure
```

The original source history is written at `0x409491..0x409508` using the vehicle's rotation matrix and model-derived emitter offset. At initialization `0x408214..0x408220` derives the offset's x component from model field `+0x808` times the float32 constant `0.7`; the other two captured components are 0 and 0.05. Recovering and validating its native production and publication is required before drawing a trustworthy plume. A preliminary calculation using the post-step position, stored rotation matrix and emitter offset matched 193 of 258 coordinate values from the 86 alive r119 snapshots; 65 differed by more than `1e-7` (maximum absolute error 0.003750004; the diagnostic uses double rather than x87 extended intermediates). At tick 518, for example, post-step z is 0 while the history reflects an earlier z. This indicates that post-step inputs alone do not reliably describe the history-write moment; capture the actual calling context before using them as a source. Reproduce with `python3 analysis/qa_harness/fun_car_effect_history_compare.py analysis/raw/qa-harness/mcr13-r119-car-effect-state/qa-io/fun_car_effect_step_state.bin`.

## Pre-contact emitter history (round 121)

The r121 isolated original run instruments the verified call from `0x408534` to `FUN_00408230`, immediately after `FUN_00408590` (RVA `0x8590`) returns and before the coordinator's ground/contact pass. The hook records P1 state, calls the original anchor routine, and does not prepare the emitter. Its manifest reports verified hooks, race entry, exit 0 and profile restoration. Executable SHA-256 is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

**Observed:** `original_low_health_emitter_source` reproduces all 261 float32 coordinates in 87 captured pre-contact movement snapshots exactly using each snapshot's pose and local emitter offset. Across consecutive snapshots, all 1,978 captured older history entries shift by one position. This resolves the r120 discrepancy: final post-contact position is not always the position used to write history. For example at tick 518 the movement-boundary z is approximately −0.00375, while the post-contact z is 0. The model-0 offset is `(-0.0624497086, 0, 0.05)` in that capture.

Native physics now publishes the model-derived source and shifts a 24-entry history at its corresponding pre-contact point when model data is available. It derives local x from `float32(+0x808 * 0.7f)` at `0x408214..0x408220`. The headless regression covers source arithmetic and history advancement; a model-0 canonical DAT asset test checks the captured emitter offset. No claim is made that native vehicle physics, other models, controlled non-physics targets, respawn history, sprite ordering or complete rendered frames match this capture. At that point the plume ring and history were not yet connected to the renderer; see round 123 below.

Reproduce the original run with the round-119 command, run name `mcr13-r121-emitter-movement` and `FUN_COSMETIC_RNG_TRACE` omitted. It additionally writes `fun_car_effect_movement_state.bin`. Validate locally:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_car_effect_emitter_verify.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a -o /tmp/mcr-car-emitter-verify
/tmp/mcr-car-emitter-verify analysis/raw/qa-harness/mcr13-r121-emitter-movement/qa-io/fun_car_effect_movement_state.bin
ctest --preset dev -R '^(fun-low-health-latch|vehicle-collision-extents-local-asset)$' --output-on-failure
```

## In-game plume rendering (round 123)

The local player and the QA controlled target now submit active low-health plume particles to the native race viewer. The viewer uses the 13-frame resource-357 bank identified in round 118, captured emission layers, the recovered particle position and animation rule, projected depth ordering among plume particles, and course visibility runs. The stationary QA fixture records its own fixed pose as its pre-contact source; it is a fixture and does not reproduce the Original target's hit-induced movement. The prepared native target's fireball is currently drawn after the plume, as observed in the r115 scene queue at this moment; sorting with all other scene objects, other configurations and RNG interleaving remain open.

**Isolated draw check:** on pinned executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, the 24 r118 Original sprite draws across both views (frames 1..12) match the native sprite compositor with the captured framebuffer backgrounds, positions and bank. The unmasked comparison has zero RGB565 differences for these draws; this does not establish general visibility or full-scene parity. The ring's captured emission layer also matches the r119 trace.

**In-game comparison:** a fresh native r123 run used the event-aligned prepared two-Laser encounter against the completed r83 Original. Four updates after defeat (Original 600, native 498), the target position and camera satisfy the same checks as round 116, bright-fire bounds match `(476,17)..(529,73)`, and the 120×90 RGB565 mismatch count is 638/10800, down from 684/10800. Nine updates after defeat (Original 605, native 503), bounds match `(475,17)..(530,74)` and the 80×70 mismatch count is 396/5600, down from 420/5600. The actual paired frames are attached in the PR. These results show a bounded improvement, not pixel-perfect parity: the stationary controlled target uses the local vehicle model, Original has different HUD and particle histories, and general scene ordering, visibility, further combat cases and exact cosmetic RNG interleaving remain unverified.

Reproduce the two checks (local canonical data and Linux SDL build required):

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_car_effect_draw_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-car-draw-verify
/tmp/mcr-car-draw-verify analysis/raw/qa-harness/mcr13-r118-car-effect-draw/qa-io/fun_car_effect_pixels.bin analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin
MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_EVIDENCE_TICKS=410,414,418,488,490,491,492,493,494,495,496,497,498,499,500,503,505 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r123-plume-native --timeout 180
python3 analysis/qa_harness/fun_laser_impact_compare.py analysis/raw/qa-harness/mcr13-r83-original-target/qa-io analysis/raw/qa-harness/mcr13-r123-plume-native --require-plume
```

## Course-object RNG and aligned plume (round 127)

The earlier r123 screenshots aligned elimination but not the interval since the first hit: Original damage transitions were at ticks 518 and 596 (78 updates apart), while native transitions were 414 and 494 (80 apart). In r125 the first native input was moved two updates later without preparing game state; the hits occurred at 416 and 494. At Original 600/native 498, all 12 active plume slots now had the same age, frame and layer, but the flattened velocity values showed the Original stream three draws ahead. With the timing aligned but before the RNG fix, the four-update region had 704/10800 RGB565 mismatches and the nine-update region had 461/5600. This is worse than the differently timed r123 image and demonstrates that timing alignment alone is not pixel parity.

**Original observation:** the r126 isolated run used canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. A fail-closed call-through trace covered the executable's 18 direct calls to `FUN_0044fcb0`; its 115 recorded transitions are continuous. The first three occurred before race entry at allocator call `0x40f839`: `0 -> 0x00269ec3 -> 0x1e278e7a -> 0xd2f65b55`. The two vehicle-impact calls at tick 518 follow. The original entry snapshot contains 11 definition-9 pickups, 11 definition-10 pickups and three definition-12 course objects; the separately captured initialized definition table marks 12 as non-animated. Native world 41 contains exactly three type-5 records at the same positions. Static x86 maps type 5 to definition 12 at `0x420162..0x42017d` and shows that allocator `FUN_0040f630` calls the shared cosmetic RNG for a non-animated definition at `0x40f7fd..0x40f839`. The source of each individual pre-race call was not logged as an allocator argument; the mapping is supported by the call-site, definition, pool and course evidence together. The runner reports verified hooks, race entry, exit 0 and profile restoration.

**Native change and bounded result:** after the initial refill pass, the Fun drive loop now advances the same cosmetic stream once for each mapped course record (types 0, 1, 2 and 5); the helper rejects an over-capacity case because full-pool course initialization is not yet reconstructed. A canonical world-41 asset test confirms the three records and resulting `0xd2f65b55` state from zero. Other course configurations, pre-existing flag occupancy, allocation failures and unrelated RNG consumers remain unverified. In r127 the aligned hit inputs and the ordinary process RNG produce the same age, frame, layer and velocity bits for all 12 original/native particles at Original 600/native 498. Their maximum position difference is `0.000208333135`, reflecting remaining source-history differences. The four-update 120×90 region has 384/10800 RGB565 mismatches, compared with 704 in r125; the nine-update 80×70 region has 182/5600, compared with 461. These are real pre-HUD game frames and are attached to the PR. They are not pixel-perfect: the native controlled target does not reproduce all Original target movement, and full scene order, the visible green spark, HUD and other cases remain open.

```sh
python3 analysis/qa_harness/fun_course_rng_trace_verify.py analysis/raw/qa-harness/mcr13-r126-cosmetic-full/qa-io/fun_cosmetic_full_calls.bin analysis/raw/qa-harness/mcr13-r126-cosmetic-full/qa-io/fun_object_pool.bin analysis/raw/qa-harness/mcr13-r66-rear-defs-a/qa-io/fun_rear_pool_defs.bin
MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_FUN_FIRST_FIRE_TICK=402 MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_EVIDENCE_TICKS=410,414,416,418,488,490,491,492,493,494,495,496,497,498,499,500,503,505 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r127-course-rng --timeout 180
python3 analysis/qa_harness/fun_plume_particle_compare.py analysis/raw/qa-harness/mcr13-r119-car-effect-state/qa-io/fun_car_effect_render_state.bin analysis/raw/qa-harness/mcr13-r127-course-rng/deathmatch-track-0-tick-498.txt --require-velocity-match
python3 analysis/qa_harness/fun_laser_impact_compare.py analysis/raw/qa-harness/mcr13-r83-original-target/qa-io analysis/raw/qa-harness/mcr13-r127-course-rng --require-course-rng
```

The r115 tick-600 scene trace also contains two nearby type-1 records at `(5.4526463, -1.6542860, 0.04)` and `(5.5126467, -1.6542841, 0.04)`, both frame 0 of the same 24×17 sprite object. Their captured color and alpha maps match bytes at DAT-357 offsets 475070 and 475478; the containing nine-frame BM15 bank starts at offset 474534. Their producer, animation lifetime, visibility and relationship to the green pixel near the fireball have not yet been established.

The r126 Original command is the round-119 controlled-target command with run name `mcr13-r126-cosmetic-full`, `--shim FUN_COSMETIC_RNG_FULL=1`, capture tick 600, and no other RNG-trace or car-effect-state flags.

## Laser vehicle-hit effect records (round 128)

On canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, the projectile manager calls `FUN_00412650` (RVA `0x12650`) after accepted damage at `0x41197f..0x4119aa`. Its weapon-ID jump table at `0x4128c4` routes ID 4 (Laser) to `0x412798`, which passes the target index and a contact-point pointer to `FUN_00407850` (RVA `0x7850`) through the shared call at `0x4128ac`. The effect manager stores a 36-byte entry, including the local point, selected effect ID, frame countdown, attachment index and flags. `FUN_00407950` (RVA `0x7950`) decrements the signed 16-bit countdown, increments the frame when it drops below 1, and reloads the definition's delay at `0x40796e..0x4079d6`. For a nonnegative attachment, `FUN_00407a70` transforms the stored local point with `FUN_0040c850` and adds the attached car's `+0xb68` render position at `0x407b52..0x407bb0`; the generated scene record points to this transformed position.

**Observed, bounded:** the previously recorded r115 prepared Laser encounter contains two active effect-manager entries with internal effect ID 16, attachment index 1 and flags 1 at each of ticks 518 and 596, coinciding with the two accepted hits. The entries contain opposite lateral local offsets near ±0.03 and local z 0.04. Their first frame is 0 with countdown 5 at ticks 518 and 596; the second pair is frame 0/countdown 1 at 600, frame 1/countdown 2 at 605, and frame 5/countdown 2 at 629. The captured scene records point to the adjacent transformed-position fields in those entries, use the same frame values and match the stored transformed coordinates. As noted in round 116, r115's wrapper did not finish its manifest; its hook log and restoration were checked and its frame region matches the completed r83 run. These records identify actual attached, animated vehicle-hit sprites, not yet the exact contribution of either sprite to the remaining pixels. They do not independently trace each creator call or establish full lifetime, pool behavior, or native parity. In particular, do not hold their world positions fixed as the car moves.

```sh
python3 analysis/qa_harness/fun_laser_impact_effects_verify.py \
  analysis/raw/qa-harness/mcr13-r115-laser-impact/qa-io
```

Next isolate the original per-sprite framebuffer changes and capture the contact-point calculation and attachment transform at their actual call boundaries. Then reconstruct the shared attached-effect manager and compare complete animations, including moving targets, rather than adding a stationary-target-only approximation.

## Laser impact blits and contact points (rounds 129-130)

**Draw observation:** the isolated r129 run on the pinned executable selected sprite objects by matching live type-1 scene records to target-attached effect-manager entries, rather than matching their dimensions. Its manifest reports verified hooks, race entry, exit 0 and restored profile. It captured 16 calls across the two views at ticks 596, 600, 605 and 629, selecting frames 0, 0, 1 and 5 of the nine-frame DAT-357 bank at offset 474534. The captured calls changed 1,955 RGB565 pixel instances. The native sprite compositor, supplied each original pre-draw background, origin, layer and captured visibility spans, reproduces every captured post-draw buffer with zero pixel mismatches. These are isolated draw comparisons, not native gameplay frames: an object can be shared by scene records, the instrumentation can affect timing, and the tick-596 view origin differs from the prior r83/r115 scene. Attribution of individual full-frame differences and depth ordering remain open.

**Contact-point observation:** the completed isolated r130 run wrapped the original projectile-contact call at `0x4118f8` and recorded inputs and the returned local point. Its manifest reports verified hooks, race entry, exit 0 and restored profile. At ticks 518 and 596, four successful calls for the target at `(5.482646, -1.539214, 0)` yielded the same four points that appear in the corresponding r115 attached-effect entries. The probe's historical participant-index field used the wrong base and is invalid in this capture; the target association here uses the captured car position. The probe base was corrected after this run. `FUN_0040a680` (RVA `0xa680`) computes a quadratic from the transformed segment and model radius at `0x40a947..0x40aa5b`, then publishes a local planar contact and relative height at `0x40aa5f..0x40aace`. The portable collision predicate now optionally returns that point and `FunFrontProjectileWorld::Hit` retains it. All 12 float32 coordinates from the four captured calls match bit-for-bit; the comparison uses an upright approximation for the boolean gate, so it verifies the point output on these inputs, not tilted-car collision parity. A headless regression retains one upright sample. Full quadratic edge cases, moving targets, effect allocation, animation lifetime and native sprite integration remain open.

Reproduce from the ignored captures and local canonical DAT resource:

```sh
c++ -std=c++20 -I include analysis/qa_harness/fun_hit_effect_pixels_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-hit-effect-pixels-verify
/tmp/mcr-hit-effect-pixels-verify analysis/raw/qa-harness/mcr13-r129-hit-effect-draw/qa-io/fun_hit_effect_pixels.bin analysis/raw/qa-harness/mcr13-r101-sprite-pixels/dat357.bin analysis/raw/qa-harness/mcr13-r129-hit-effect-draw/qa-io/fun_hit_effect_visibility.bin
c++ -std=c++20 -I include analysis/qa_harness/fun_contact_point_verify.cpp -o /tmp/mcr-contact-point-verify
/tmp/mcr-contact-point-verify analysis/raw/qa-harness/mcr13-r130-contact-point/qa-io/fun_contact_points.bin
ctest --preset dev -R '^fun-projectile-owner$' --output-on-failure
```

The r129 original command is the round-117 command with run name `mcr13-r129-hit-effect-draw`, `--end-tick 640`, `FUN_HIT_EFFECT_PIXELS=1` instead of `FUN_FIREBALL_PIXELS=1`, and capture ticks 596, 600, 605 and 629. The r130 command uses that prepared encounter with run name `mcr13-r130-contact-point`, `--end-tick 620`, `--contact-probe`, no pixel flags and capture tick 600. The original draws, extracted local DAT and point traces remain ignored.

## Native attached Laser impacts (round 132)

The native Fun drive loop now adds the recovered nine-frame impact effect for each accepted Laser hit, including hits from hosted participants; blocked hits create none. The effect advances once in the creation step, with a six-update frame countdown, and removes finished entries by swap-and-recheck, following `FUN_00407850` / `FUN_00407950` on canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. It retains the victim, contact-local point and projectile layer. At scene publication the participant's model-centered render position and rotation transform the point, following `FUN_0040c850` at `0x40c850..0x40c892` and the attached branch at `0x407b52..0x407bb0`. A headless test reproduces one original tick-600 transformed point bit-for-bit, and another covers the captured frame/countdown sequence. The viewer loads the identified local DAT-357 bank and draws after the plume and before the fireball, matching the sampled r115 scene list.

**Bounded in-game result:** the r132 native frontend run uses the same prepared two-hit fixture as r127. At Original 600/native 498 and Original 605/native 503, both sides have two impact sprites at frame 0 and frame 1 respectively; maximum point-coordinate difference is `1.54972076e-6` world units. The four-update 120×90 RGB565 region has 328/10800 differing pixels (r127: 384), and the nine-update 80×70 region has 94/5600 (r127: 182). These real pre-HUD frames are attached to the PR. This is an improvement, not pixel-perfect parity: the fixture's target is stationary, the original target moves after the first hit, global depth sorting with unrelated objects is not implemented, other weapons' effects and full shared effect-pool allocation remain open. The native Laser-only list is capped at 140 and drops later entries when full; this is not a reconstruction of the original shared pool's eviction. The visual requires model contact-anchor data.

```sh
MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_FUN_FIRST_FIRE_TICK=402 MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_EVIDENCE_TICKS=410,414,416,418,488,490,491,492,493,494,495,496,497,498,499,500,503,505 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r132-impact-state --timeout 180
python3 analysis/qa_harness/fun_laser_impact_compare.py analysis/raw/qa-harness/mcr13-r83-original-target/qa-io analysis/raw/qa-harness/mcr13-r132-impact-state --require-course-rng --laser-impact-source-dir analysis/raw/qa-harness/mcr13-r115-laser-impact/qa-io
ctest --preset dev -R '^(fun-projectile-owner|fun-low-health-latch)$' --output-on-failure
```

## Physics-driven comparison target (round 133)

The original r121 pre-contact movement snapshots show the prepared target at z `-0.00020833334161175622` and vertical velocity about `-0.025` before the ground pass from ticks 570 through 596. The existing native controlled target did not execute physics and instead sampled a fixed, settled z of zero. In the r132 comparison this made all 12 tick-600 plume particles `0.000208333135` world units too high; exactly one of their screen anchors crossed a pixel boundary at each of the 600/498 and 605/503 comparisons.

A QA-only opt-in, `MCR_QA_FUN_TARGET_PHYSICS=1`, now runs the same `step_original_vehicle` path used by the local car for each controlled participant, including the pre-contact emitter-history write. The fixture remains fixed by default. In the completed r133 native frontend run, the same two Laser hits occur at native ticks 416 and 494, 78 updates apart as in the Original. At Original tick 600/native tick 498 the 12 active plume slots still have matching ages, frames, layers and velocities, and the maximum coordinate difference falls to `4.76837158e-7`. The two impact sprites match their sampled frames and are within `1.54972076e-6` world units of r115.

**Bounded pixel result:** in the 90×90 gameplay region `(450,0)..(539,89)`, which contains the explosion, plume and hit sprites, all 8,100 RGB565 pixels match at both Original 600/native 498 and Original 605/native 503. The wider 120×90 first region differs in 282 pixels, all outside this effect region, where the Original shows two-player overlay content absent from native. The wider 80×70 second region has 13 differing pixels outside the effect region. Full screens, first-hit motion, other viewing angles, target models, effects and the general combat goal remain unverified. This is a physics-driven controlled fixture, not a claim that native ordinary multiplayer presentation or all Original movement matches. The PR contains the actual full game frames and matching enlarged effect crops.

```sh
MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_FUN_TARGET_PHYSICS=1 MCR_QA_FUN_FIRST_FIRE_TICK=402 MCR_QA_FUN_TARGET_DISTANCE=0.9 MCR_QA_EVIDENCE_TICKS=410,414,416,418,488,490,491,492,493,494,495,496,497,498,499,500,503,505 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture --controlled-participants 1 --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r133-physical-target --timeout 180
python3 analysis/qa_harness/fun_plume_particle_compare.py analysis/raw/qa-harness/mcr13-r119-car-effect-state/qa-io/fun_car_effect_render_state.bin analysis/raw/qa-harness/mcr13-r133-physical-target/deathmatch-track-0-tick-498.txt --require-velocity-match
python3 analysis/qa_harness/fun_laser_impact_compare.py analysis/raw/qa-harness/mcr13-r83-original-target/qa-io analysis/raw/qa-harness/mcr13-r133-physical-target --require-course-rng --laser-impact-source-dir analysis/raw/qa-harness/mcr13-r115-laser-impact/qa-io --require-physical-target
ctest --preset dev -R '^fun-qa-stationary-participant$' --output-on-failure
```

## Plasma Original draw and aligned gameplay (rounds 201–203)

**Original draw observation:** the hash-pinned executable (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`) was run in isolated `mcr13-r201-plasma-draw`, purchasing Plasma and firing normally on world 41. It exited 0 with verified hooks, race entry and restored profile. The call-through probe identifies the Plasma scene sprite by its observed slot 1, and captures its unchanged `FUN_00401120` (RVA `0x1120`) blit along with the original visibility spans. The native compositor, using each captured background, sprite origin, frame and spans, reproduces **12 draws, 1,943 changed pixel instances and zero mismatches**. Removing the mask also produces zero mismatches in these samples: they do not exercise visible occlusion. Static instructions `0x411fa3..0x41202f` perform signed lifetime division and write the resulting frame to the scene record; `0x423f11..0x423f66` prepares the sprite and calls the blitter. The canonical DAT SHA-256 is `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`; bank 21 at DAT-357 offset 52048 has one frame.

**Prepared gameplay:** r202 places the Original car at the same world-43 pose as the earlier Missile fixture, equips Plasma and lets the original firing and projectile paths run. r203 prepares the corresponding native car pose and chooses the same model, paint and realistic shadow setting; the native projectile uses its ordinary simulation and renderer. At Original 510/native 406 and Original 528/native 424, projectile XYZ, direction, lifetime and layer match exactly in the captured precision. Both 60×40 projectile-centered regions match in RGB565 (**0/2,400 differing pixels**); each full 640×460 frame still differs by **825/294,400 pixels**, including pickup placement. The attached PR images are the actual pre-HUD gameplay frames and nearest-neighbor enlargements. These two moments do not establish pixel parity for occluded Plasma, impacts, other courses or views, or the full combat system.

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/qa_harness/fun_purchase_contact_run.py --name mcr13-r201-plasma-draw --drivers 2 --buy weapon:4 --model 3 --world 41 --p0-key 500:506:0x40 --end-tick 560 --timeout 480 --gate-refs analysis/raw/qa-harness/gate-refs/mcr13-r11-calib-armor-a --shim SCENE_DUMP=1 --shim FUN_SPRITE_PIXELS=2 --shim FUN_SPRITE_VISIBILITY=1 --shim FUN_CAPTURE=504 --shim FUN_CAPTURE=510 --shim FUN_CAPTURE=516 --shim FUN_CAPTURE=522 --shim FUN_CAPTURE=528 --shim FUN_CAPTURE=534 --shim FUN_CAPTURE=540 --keep-frames --iso /mnt/asphalt
# Extract resource 357 from the canonical DAT to ignored local storage.
python3 -c 'import struct; from pathlib import Path; f=Path("extracted/asphalt-duell/datfile.dat").open("rb"); f.seek(357*8); off,n=struct.unpack("<II",f.read(8)); f.seek(off); Path("analysis/raw/qa-harness/mcr13-r201-plasma-draw/dat357.bin").write_bytes(f.read(n))'
c++ -std=c++20 -I include analysis/qa_harness/fun_sprite_pixels_verify.cpp build/dev/libmcr_vehicle_render_data.a build/dev/libmcr_core.a -o /tmp/mcr-plasma-sprite-verify
/tmp/mcr-plasma-sprite-verify --plasma analysis/raw/qa-harness/mcr13-r201-plasma-draw/qa-io/fun_sprite_pixels.bin analysis/raw/qa-harness/mcr13-r201-plasma-draw/dat357.bin analysis/raw/qa-harness/mcr13-r201-plasma-draw/qa-io/fun_sprite_visibility.bin
python3 analysis/qa_harness/fun_prepared_pose_run.py --world 43 --weapon 2 --name mcr13-r202-w43-plasma-original --pose-um=-3370000,3200000,0,1570796,0,1000000 --scene-dump --end-tick 550 --capture-tick 504 --capture-tick 510 --capture-tick 516 --capture-tick 522 --capture-tick 528 --capture-tick 534 --capture-tick 540 --timeout 600 --iso /mnt/asphalt
MCR_QA_CAPTURE_PRE_HUD=1 MCR_QA_FUN_STEEP_PLASMA=1 MCR_QA_MATCH_REALISTIC_SHADOWS=1 MCR_QA_FUN_CAPTURE_STATE=1 MCR_QA_EVIDENCE_TICKS=400,406,412,418,424,430,436 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --plasma-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr13-r203-w43-plasma-native --timeout 180
python3 analysis/qa_harness/fun_steep_plasma_visual_compare.py analysis/raw/qa-harness/mcr13-r202-w43-plasma-original/qa-io analysis/raw/qa-harness/mcr13-r203-w43-plasma-native analysis/raw/qa-harness/mcr13-r203-w43-plasma-native/pr-evidence --expect-matched-regions
```

## Cluster fragment sprite and machine-gun tracer status (passes V1 and V2)

Pinned executable `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
canonical DAT `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Labels: **observed** means read from an existing capture, the DAT or the pinned
disassembly; **inferred** follows from observed facts but is not measured directly;
**unverified** is not yet checked.

### Observed in existing original captures (pass V1)

- **Weapon descriptors.** In all 255 captured manager snapshots (`qa-io/fun_projectile_510.bin`,
  `0x60bc` bytes, descriptor at `manager+0x230+20*ID`), weapon 9 is (resource 2, subtype 1, frames 1,
  divisor 4, parameter 0). Weapon 0 is (resource `0xffff`, subtype 3, frames 0, divisor 0, parameter 0),
  the machine gun, see pass V2.
- **Scene slots.** In all 153 captured scene lookups (`scene_effects_*.bin`), the 26 type-1 effects
  (20, 21, 22, 23, 40, 41, 42, 50, 51, 60, 100, 110–123, 160) take slots 0–25 in ascending effect order.
  Effect 22 is slot 2.
- **Bank order.** A scan of DAT resource 357 finds 26 BM15 headers, in this order: 9944, 52048, 55067,
  55695, 73313, 79005, 84697, 85703, 94356, 103390, 113592, 130138, 142829, 178661, 222645, 459151,
  474534, 489458, 501246, 565031, 575374, 650329, 703254, 704428, 705602, 1124481. Slot k is therefore
  the k-th bank. Slots 1 (effect 21, Plasma) and 3 (effect 23, Quantumtorpedo) point at banks already
  compared with original pixels (rounds 99–101), which supports the same mapping for slot 2.
  This is observed for the slot and order; the match of every other effect ID to its bank is inferred
  from the same ordering.
- **Effect 22** is at resource offset `55067`: one frame, 8x7, anchor `(-4, 0)`, 256-entry palette.
  The asset test `asphalt-duell-bm15` checks this bank and the offsets and frame counts of all 26 banks.
  It passes against the local DAT and exits 77 when the DAT is absent.
- **Rear-item banks** 40, 41, 42, 50 and 51 (offsets 73313, 79005, 84697, 85703, 94356) match the loader
  in `src/app/native_race_viewer.cpp` (rear-object block, comment citing `FUN_0040f060`).
- **Banks with no native draw** (no consumer identified in this pass; Nitro, Jumpjet and shield visuals are
  not drawn natively in the current survey): 20 (30 frames, 74x73), 60 (30, 14x18), 112 (19, 28x34),
  113 (22, 96x95), 114 (9, 26x18), 115 (9, 24x17), 116 (10, 26x19), 117 (30, 28x32), 118 (9, 10x12),
  119 (29, 96x36), 120 (30, 44x36).

### Native change (pass V1)

Weapon 9 composites bank 22 through the type-1 compositor used for Plasma and Quantumtorpedo, at frame 0
(one frame, so the index is 0 for every lifetime). The 3-by-3 marker is kept only as the fallback when the
bank does not load.

Native before/after, same fixture (`analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1
--cluster-fixture`, `MCR_QA_EVIDENCE_TICKS=520,560,600`, under `xvfb-run -a`). The "before" binary is the
working tree with only the fragment hunk reverted to `HEAD`, built in scratch. Measured pixel differences:

| Tick | Differing pixels (full frame) | Bounding box | Observation |
|---|---|---|---|
| 520 | 0 | none | Identical, no fragment yet; also shows the fixture is deterministic |
| 560 | 5 | x 326–347, y 212–231 | First fragment sprite |
| 600 | 159 | x 283–373, y 208–239 | White 3x3 markers replaced by red round sprites around the car |

Files (ignored): `analysis/raw/pr-evidence/mcr13-visual/fragment-before-after-tick600.png` (labelled
crop, 4x), `cluster-before/` and `cluster-after/` (full frames). The `cluster-*-run.log` files hold the
harness output.

**Not measured:** there is no original fragment frame, so no original-versus-native mismatch count
exists for weapon 9. The numbers above are native-to-native only.

### Machine gun (weapon 0): static decode of the subtype-3 tracer (pass V2)

Observed in the pinned disassembly (`analysis/raw/mcr13-combat/text.dis`):

1. **Producer `0x41203c`** (subtype-3 target of the jump table at `0x41217c`). Appends a 40-byte record to the
   list at scene `+0x91a4` (count `+0xdee8`, capped at 400). Record fields: `+0` the shot-record pointer;
   `+0xc` the layer byte copied from shot `+0x2b`; `+0xe` active flag 1; `+0x14..+0x1c` the components
   `V_i = P_i − 0.025·D_i·S`, where `P` is the shot position at shot `+0`, `D` the direction at `+0xc` and
   `S` the value at `+0x18`. The constant 0.025 is the float at `0x45c5f8`.
2. **Type-3 handler `0x4243ce`** (draw switch `0x4244e8`). Passes the line object at scene `+0x1085c`,
   the layer byte (`+0xc`), the int16 words at `+4/+6` and the words at `+0x20/+0x24` to `0x437660`. It calls
   the course-run routine `0x437750` only when that returns nonzero (`0x4243f2–0x424400`).
3. **Line entry `0x437660`.** Stores the endpoints and layer into the object (`+0x3c..+0x78`) and writes a
   layer-derived mask to object `+0x64` (`0x4376a4`). It calls the bounds check `0x4376f0` and the
   visibility gate `0x4378f0`, and returns their combined result. The mask values 6 (layer 0) and 4
   (otherwise) come from the earlier decode and are **unverified** in this pass.
4. **Course-run routine `0x437750`** (from the earlier decode, **unverified** in this pass). Calls the line
   routine `0x4377a0` at `0x437794`.
5. **Pixel routine `0x4379a0`** (called from `0x4377a0` at `0x43783f` and `0x4378cc`). Read from the
   instructions:
   - finds the run for the pixel through the row table at object `+0x5c`, and skips the pixel when the run
     flags AND the object mask at `+0x64` are nonzero (`0x4379d3`);
   - computes the weight `w = tri(T)/2`, where `tri(T) = T` for `T ≤ 255` and `512 − T` otherwise (`T` is the
     first stack argument; `0x4379dd–0x4379f5`, `0x437a28`);
   - for each channel the instructions compute `((dst & mask)·(255 − w) + colour·w) >> 8`, with colour words
     `+0x7c` (R), `+0x80` (G), `+0x84` (B), masks `+0x1c`, `+0x1e`, `+0x20`, and the destination buffer at `+0x54`
     with row pitch `+0x14`.
   - **Unverified:** the channel recombination with the masks and the final store (`0x437a87–0x437a96`). The
     output address was not traced through the saved-register offsets.
6. **Colour.** `0x437610` pushes `0x00FFF080` at `0x43762a` and calls `0x437930` at `0x43764a` with ecx = the
   line object. The argument is observed. Inferred: `0x437930` packs the channels into the colour words, but
   its writes were not decoded in this pass.

**Unresolved (why weapon 0 stays a marker):** the line object's own format fields (masks `+0x1c..+0x20`,
shifts and widths `+0x24..+0x38`) have no writer I could identify. `0x437aa0` writes 555 values to a different
object (`+0x1a5c4`, Laser), so it does not apply here. `0x429840` is a `ret` stub. Pixel parity cannot be
claimed from this static reading.

**Capture needed** (not run; no Wine was used in this pass): repeat the round-47 machine-gun run
(`mcr13-r47-machinegun-audio-a`, see [round 47](MCR-13-COMBAT-PRESENTATION.md#round-47-machine-gun-impact-variants-and-shared-draws))
with a pre-HUD frame (`MCR_QA_CAPTURE_PRE_HUD=1`) at a tick where a shot is on screen, plus a read-only shim
dump of the 0x100-byte line object at scene `+0x1085c` and the record arguments at entry to `0x437750`. That
dump fixes the format fields and the colour expression, and the frame supplies the pixel comparison.
Pass V4 gives the render schedule that the existing machine-gun runs lacked and the dump that now exists.

### Other visuals found in this pass (not changed)

- **Fitted overlay.** `render::draw_explosion` runs in the canonical destruction block (call at
  `src/app/native_race_viewer.cpp:3862`; the comment at line 3825 says the fitted fire/smoke layer is still
  required). It draws above the debris and is not gated by the DAT 357 fire bank. Removing it needs a native
  destruction frame compared against an original frame; the round-117 run
  (`mcr13-r117-fireball-draw`) contains fireball-sprite evidence only.
- **Collision spark.** Effect 110 is the bank the viewer draws for collision sparks (`spark_sprite_bank`,
  `find_bm15_spark_bank`); `MCR-11-2-COLLISION-SPARK.md` names the same entry.

### Pass V3: original fragment draws and the machine-gun capture attempt

Observed (headless run `mcr13-visual-cluster-sprite`, pinned EXE):
`fun_sprite_pixels_verify --fragment` replayed 32 original fragment draw records
with the native compositor: 762 changed pixel instances, 0 mismatches. The text
sidecars list 12 draws over 3 objects while the binary dump holds 18 distinct
placements, so 32 is a count of verified records, not of fragments. This is a
sprite-level result. Full-frame parity is not shown: camera, paint and the
second car differ between the two builds' frames.

Observed (`mcr13-visual-mg-diag` and related runs): the purchased machine gun
fired and damaged the second car, but the hook on the line routine logged no
calls and the line object at scene `+0x1085c` was not written in ticks 495 to
560. Pass V4 explains the null result: the subtype-3 draw runs only inside the
render entry, and no captured tick with a live shot was rendered. The wrong
scene base and wrong hook address explanations are excluded. `fun_line_pixels_verify`
and the portable `fun_tracer_line` module have only synthetic-test coverage and are
not used by the viewer, which still draws the 3x3 marker.

### Pass V4: render-gated draw path and the missing capture (no Wine run)

Pinned executable re-checked: SHA-256 `75df2508...` from `/mnt/asphalt`, read with
`objdump` only; `analysis/raw/mcr13-combat/text.dis` agrees with the bytes below.

**Clarifications (the task premise and the earlier decode)**

- The projectile-update call is `FUN_00411e10` at `0x420eeb`, inside `FUN_00420e80`
  (`0x420e80`). `0x41203c` is the subtype-3 case of that routine's switch (jump table
  `0x41217c`: subtype 0 `0x411e56`, 1 `0x411fa3`, 2 and out-of-range `0x412158` (skip),
  3 `0x41203c`, 4 `0x4120b0`), not a call site.
- Projectile records start at manager `+0x2f8 + 48·i`. The dispatch pointer `esi` is
  record `+0x20` (`0x318`), so the ID byte is record `+0x28` (manager `+0x320`) and the
  subtype is `manager+0x234 + 20·ID`. The producer's shot pointer is `esi−0x20`. The
  `fun_proj_state.bin` rows use this same base, so their field offsets are consistent.

**Observed (static)**

- Spawn `FUN_00411390` creates no record when the manager count is 500 (`0x1f4`, `0x41145b`).
- Subtype-3 producer `0x41203c` skips when `scene+0xdee8` is 400 (`0x412048`) and sets
  `scene+0x1afdc = 4`. Otherwise it writes a 40-byte record at `scene+0x91a4 + 40·count`
  (`0x412068`): `+0` shot pointer, `+0xc` layer byte (shot `+0x2b`), `+0xe` = 1,
  `+0x14..+0x1c` the components `P − 0.025·D·S`. It writes none of `+0x4`, `+0x6`, `+0x8`,
  `+0xd`, `+0x20`, `+0x24`.
- Scene base: `FUN_004215c0` sets `ebp = coord+0x843c` (`0x421843`) and passes it as `ecx`
  to `FUN_00423c50` (`0x421880`). The shim's `g_race_coord + 0x843c` is the same `this`.
  The shim's two relevant hook sites hold the expected targets: `0x424400` calls `0x437750`
  and `0x437794` calls `0x4377a0`. The shim's fail-closed install check passes, so the hook
  addresses are not the defect. The `0x437660` call at `0x4243ed` is not hooked.
- Draw: `FUN_00423c50` walks `scene+0x1ac04` (`0x424118`) and dispatches on the byte at `+0xd`
  (`cmp $4`, table `0x4244e8`: 0 `0x4241b5`, 1 `0x42412c`, 2 `0x42437c`, 3 `0x4243ce`,
  4 `0x42440a`). Subtype 3 calls `0x437660` and calls `0x437750` only when that returns
  nonzero (`0x4243f2..0x424400`).
- The render entry `FUN_004215c0` calls `FUN_00420e80` (`0x4215de`) and `FUN_00423a20`
  (`0x4215f5`) before the draw at `0x421880`. The draw therefore runs only in a rendered
  frame. The race loop also has a step-only path (`0x41f4f3`, then `FUN_00420e80` and
  `FUN_00423a20`); how often that path ran in these captures was not measured.

**Measured in existing captures (read only)**

- Every machine-gun run skipped non-captured renders. `RENDER_STRIDE=1000000000` is set in
  `mcr13-visual-mg-diag`, `-obj`, `-orig`, `mcr13-r47-machinegun-audio-a`,
  `mcr13-r48-machinegun-edge-a`, `mcr13-r53-w41-airborne-machinegun-a` and
  `mcr13-t-mg-sustained-a`; `1000000` in `mcr13-w42-mg`. The shim calls the real render
  only for captured ticks or when the stride matches (`hook_loop_render`). In `-obj` the
  rendered frames are 510, 540 and 569.
- `fun_proj_state.bin` (same count and ID pattern in `-diag`, `-obj`, `-orig`): one live projectile with ID 0
  (subtype 3) at ticks 504–509 and 528–533, and none at 510 or 540. No live shot was rendered.
- `fun_line_object.bin` (`-obj`, ticks 495–560, 66 rows): every row is byte-identical, with
  50 nonzero bytes (the initial state). No `0x437660` write occurred on a rendered tick.
- No `line_run` line appears in any `shim.log` of the 293 QA directories, and no
  `fun_line_dda.bin` exists in any run.

**Interpretation.** The null result follows from the capture schedule, not from the static
decode in pass V2, which stands. No shim hook-address or scene-base bug was found.

**Still unverified**

1. The subtype byte `+0xd` of the 40-byte records. No byte store (immediate or register) to
   `+0xd` in the producer, `FUN_00423a20`/`FUN_00423910` or `FUN_00424610` was found; the
   search covered the whole dump for byte stores. If `+0xd` is not 3 at draw time, weapon 0
   never reaches `0x4243ce`, and the route is different. This is the main open point.
2. Whether `FUN_00423a20`/`FUN_00423910` write `+0x4`, `+0x6`, `+0x8`, `+0x20` and `+0x24`
   (not traced in this pass).
3. The line object's format and colour (pass V2) and the pixel output.

**Shim change (not built into `analysis/raw/qa-harness/bin`)**

`FUN_SCENE_BUCKETS=1` (`analysis/qa_harness/shim/dinput_qa_shim.c`, `dump_scene_buckets`)
appends a row to `qa-io/fun_scene_buckets.bin` after the render of each captured tick. It is
read-only. Row layout (little-endian `u32` unless noted): row bytes (whole row), captured tick,
game tick, counts at `scene+0xdedc..0xdeec` (five words), overflow `scene+0x1afdc`, draw-list
heads `+0x1ac04`, `+0x1ac08`, `+0x1ac0c`, chain length, bucket-3 count (capped at 400). Then,
per chain node (from `+0x1ac04`, linked by `+0x10`), a `u32` scene offset and the node's first
40 bytes. Then the bucket-3 records (40 bytes each, `scene+0x91a4`) and the 0x100-byte line
object at `scene+0x1085c`. The file compiles and links with the `build_shim.py` flags into
`build/agent-visual/shim-check/` (clang `-Werror`, `lld-link`). It was not run.

**Next capture (not run; for the owner of the Wine runs)**

Keep the pose-preparation, `FUN_PROJ_STATE_*` and `KEY` lines from
`mcr13-visual-mg-diag/config.txt`, and set:

```
MAX_SIM_TICKS=560
RENDER_STRIDE=1000000000
FUN_TRACE=1
FUN_LINE_PIXELS=1
FUN_SCENE_BUCKETS=1
FUN_CAPTURE=505
FUN_CAPTURE=530
```

Use `MCR_QA_CAPTURE_PRE_HUD=1` for the pre-HUD frames. Expected results: `fun_line_object.bin`
rows at 505 and 530 change if `0x437660` runs; `shim.log` gains `line_run call=` lines if
`0x437750` runs; `fun_scene_buckets.bin` shows whether bucket-3 records carry `+0xd = 3`
(question 1). Keep the runner's isolation, bounded execution and per-run cleanup.

**Native viewer.** Unchanged. The path is not conclusive: the subtype byte, the record fields,
the line-object format and the pixel routine are unverified, so the 3x3 marker stays.

### Pass V5: captured line pixels, endpoint order and the native tracer (machine gun)

Runs (ignored local raw): Original `mcr13-v4-mg-line-b` and `mcr13-v4-mg-line-c` (executable SHA-256
`75df2508...`, two drivers, `FUN_LINE_PIXELS=1`, `FUN_SCENE_BUCKETS=1`, `FUN_CAPTURE=505` and `530`);
native `mcr13-v5-mg-native-e` (before the endpoint fix), `-f` and `-g` (after it, `-g` with
`MCR_QA_EVIDENCE_TICKS=401,426`).

**Shim fault (observed).** `mcr13-v4-mg-line-a` ended with exit 137 at DDA row 71. The run-table
reads in `hook_line_run` and `hook_line_dda` were unguarded `memcpy` calls on entries that could be
unmapped. Both now read the table and each entry with `ReadProcessMemory`, accept entries in
`0x10000..0x7fff0000`, and zero the run on failure. The rebuilt DLL has SHA-256 `0c552bab...`. Runs
`-b` and `-c` completed with `runner_exit 0`, hooks verified and the profile restored.

**Subtype (observed).** In `-c`, the bucket-3 records at ticks 505 and 530 have `+0xd = 3`, are
active and are in the draw chain. The store that writes `+0xd` is still not traced.

**Original line pixels (observed).** `fun_line_pixels.bin` holds, per call, the 0x100 line object and
the 640x220 RGB565 raster before and after the call. Each of the four calls changes 45 pixels.
`fun-tracer-line-capture` runs that verifier on the ignored local capture and skips without it,
so no Original pixels are tracked.

| Call | Tick | P1 (`+0x44/+0x48`) to P2 (`+0x3c/+0x40`) | Changed pixels | Replay mismatches (full raster) |
| --- | ---: | --- | ---: | ---: |
| 0 | 505 | (263,80) to (308,95) | 45 | 0 |
| 1 | 505 | (407,123) to (452,138) | 45 | 0 |
| 2 | 530 | (248,75) to (293,90) | 45 | 0 |
| 3 | 530 | (392,118) to (437,133) | 45 | 0 |

- `fun_line_pixels_verify` on `-b` and `-c`: `calls=4 matched_dda=4 skipped=0
  original_changed_pixels=180 mismatches=0`.
- Side-by-side images (original before, original after, native replay with its mismatch count):
  `analysis/raw/qa-harness/mcr13-v5-mg-line-sbs/call0-tick505-sbs.png`,
  `call1-tick505-sbs.png`, `call2-tick530-sbs.png`, `call3-tick530-sbs.png`, with `summary.json`.
  Each replay has 0 mismatches over 640x220.
- Two adjacent rasters per tick: the framebuffer addresses differ by exactly one raster (281,600 bytes)
  at tick 505 (`0x2d86420`, `0x2dcb020`).

**Endpoint order (observed by replay).** Swapping P1 and P2 changes 46 pixels in each of the four
calls. The captured order (P1 = `+0x44/+0x48`) is therefore required. The native branch had the order
reversed (tail as P1); it is corrected below.

**Native projection (observed, before the fix).** Probe in `-e` (camera `6269,2370`): shot 1 head
relative `263,200` and tail relative `308,215`; shot 2 head relative `248,195`. The Original's
relative endpoints are the same values shifted by 120 px in y (the two camera origins differ by that
amount). The absolute positions match the Original raster base `6269,2490` from the frame analysis.
The probe lines were removed from the viewer after this pass.

**Native change.** The weapon-0 branch of `src/app/native_race_viewer.cpp` draws the tracer with
`render::draw_original_tracer_line` (RGB565 masks `F800/07E0/001F`, colour `0x00FFF080`) instead of the
3x3 marker. P1 is the head and P2 the tail, as captured. The first version had them reversed. A
diff of the tick-401 frames of `-e` and `-g` changes 33 pixels, all inside `x 263..296, y 200..212`.
The tracer is visible at tick 401 in `-g`. The final-state frame of `-f` (no tick capture, tick not
recorded) shows no tracer.

**Still unverified (not claimed).**
1. Frame-level parity. The native smoke is single-driver, the Original capture is the two-driver
   purchase layout, and the Original's tracer from call 0 does not appear in its final frame. The
   frame composition is not understood, so no frame-level mismatch count exists.
2. Visibility gate `FUN_004378f0`, bounds check `FUN_004376f0` and run-table skips are not applied
   natively and were not exercised separately.
3. Layers other than 0 (mask at `+0x64`), and the producer's write of `+0xd`.
4. Visual parity is pixel-level for the four captured calls only.

## Rear items on the ground (pass V6)

Pinned executable `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
canonical DAT `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Labels follow the earlier passes: observed (capture or disassembly), inferred, unverified.

### Static draw path (observed in `analysis/raw/mcr13-combat/text.dis`)

1. **Scene emitter `FUN_0040fb10`** (`0x40fb74..0x40fbe2`). For an initialized rear object it appends a
   28-byte record at `scene+0x1b84 + 28·count` (count `scene+0xdee0`, cap 1000, overflow flag `+0x1afdc`).
   Fields: `+0` the rear pool record, `+0xc` pool byte `+0x15` (read as the layer: inferred from the blitter's use of the
   byte, all captured values are 0), `+0x14` the sprite object `scene+0x1aa6c + 4·slot`, `+0x18` pool byte `+0x17`
   (animation frame), `+0xe` a register value (`%bl`, not identified), `+0x19 = 1`.
2. **Draw walker `FUN_00423c50`, type-1 handler `0x42412c`.** It stores the view raster base and pitch in the
   sprite object (`+0`, `+0x14`), calls the placement routine `0x401050` with the node screen position and the
   frame byte `+0x18`, then the course-run builder `0x44c0c0` and the blitter `0x401120` with the layer byte
   `+0xc` as its flag (`0x4241ab`). `0x401050` writes the frame to object `+0x68`, the origin to `+0x50/+0x54`
   (node position plus the frame descriptor's x and y offsets) and the clip rows to `+0x58..+0x64`.
3. **Blitter `0x401120`.** Layer mask 6 for layer 0, 4 for other layers, none for `0xff`; runs skip pixels whose
   mask intersects (already documented for the Plasma sprite in pass V1 and the round-101 notes).
4. **Slots and banks.** Slots 4..8 are DAT 357 effects 40 (standard mine, offset 73313), 41 (EMP mine, 79005),
   42 (clustermine, 84697), 50 (oil, 85703) and 51 (glue, 94356). The bank order matches pass V1.
5. **Animation.** Mines (definitions 0 and 3) cycle frames 0..9 with countdown 8 (round 66). Oil and glue keep
   the frame drawn once at placement, `floor(draw·10/32767)` at `0x40f839..0x40f85a` (round 67). Clustermine
   has one frame. The pool bytes of all five captured items agree with these rules (table below).

### Captures and draw-level results

Each run: `fun_purchase_contact_run.py --buy defense:N --model M --p0-key 500:506:0x80 --end-tick 580 --rear-trace
--keep-frames` with `--shim SCENE_DUMP=1 --shim FUN_REAR_SPRITE_PIXELS=1 --shim FUN_SPRITE_VISIBILITY=1` and
`FUN_CAPTURE` at ticks 520, 540 and 560. P0 buys in the garage and drops the item at tick 504 and stays
parked. P1 is parked. The isolated runner exited 0 with verified hooks, race entry and a restored profile.
Smoke test before the first run: `20261211T014841Z-1704591`, passed.

| Item | Run (ignored raw) | Model | Records | Slot / bank | Frames seen | Changed px | Masked mismatches | Unmasked mismatches |
| --- | --- | ---: | ---: | --- | --- | ---: | ---: | ---: |
| Standard mine (0) | `mcr13-v1-mine-m4-a` | 4 | 8 | 4 / 40 | 2, 4, 7, 0 | 1,728 | 0 | 0 |
| Oil (1) | `mcr13-v1-oil-m4-a` | 4 | 8 | 7 / 50 | 0 | 2,504 | 0 | 0 |
| Glue (2) | `mcr13-v1-glue-m4-a` | 4 | 8 | 8 / 51 | 0 | 2,520 | 0 | 0 |
| EMP mine (3) | `mcr13-v1-emp-m4-a` | 4 | 8 | 5 / 41 | 2, 4, 7, 0 | 1,758 | 0 | 0 |
| Clustermine (4) | `mcr13-v1-cluster-m6-a` | 6 | 8 | 6 / 42 | 0 | 1,976 | 0 | 0 |

Each record is one blit (two views at ticks 520, 540, 560 and 589). "Masked" uses the original's captured course
spans with `composite_original_weapon_sprite`. "Unmasked" omits the spans, which is the arithmetic of the
viewer's previous `composite_bm15_sprite`. Both reproduce every post-blit pixel of the original, given the
captured pre-blit background, origin, frame and layer. No captured draw is occluded, so the two columns agree.
Pool-byte checks (`pool_anim.py` on `fun_rear_objects.bin`, ticks 504..589, slot 25): mine and EMP mine frames
cycle 0..9 with countdown bytes between 1 and 7 (first value 7); oil and glue hold frame 0 and countdown 0; the
clustermine holds frame 0.

Verifier: `build/dev/mcr_fun_rear_sprite_verify --out DIR fun_rear_sprite_pixels.bin dat357.bin
fun_rear_sprite_visibility.bin` (source `analysis/qa_harness/fun_rear_sprite_verify.cpp`; the DAT 357 copy is a
local resource dump, not tracked). CTest `fun-rear-sprite-*` runs all five captures and skips with status 77
when a capture is absent. Sheets (ignored, original pixels): `analysis/raw/pr-evidence/mcr13-visual/`
`mcr13-v1-{mine-m4-a, oil-m4-a, glue-m4-a, emp-mine-m4-a, cluster-m6-a}-sheet.png`, generated by
`analysis/qa_harness/fun_rear_sprite_sheet.py`. Each row: original before, original after, native composite,
and a difference panel.

### Native change

`src/app/native_race_viewer.cpp` (rear block): the DAT 357 banks now go through `composite_rear_sprite`, which
uses `composite_original_weapon_sprite` with native course-visibility runs for layer 0, the same path as the
Plasma and Quantumtorpedo sprites (`build_native_visibility_runs` with the course camera). The 3x3 marker
remains only as the fallback when DAT 357 is absent.

### Not verified (bounded)

1. **Placement at frame level.** The purchase runs write no `telemetry.bin`, so no per-view camera is recorded
   and the native origin is not compared with the original `+0x50/+0x54`. The projection is the function the
   verified Plasma and EMP paths already use.
2. **Draw order.** The viewer composites rear sprites after the mesh pass. The original sorts scene records by
   depth (`FUN_00423a20`). No measurement covers rear sprites against car or effect sprites.
3. **Occlusion.** The masked path is the original's layer-0 rule, but no captured draw is occluded, so the native
   visibility change is unmeasured. Other layer values are unobserved.
4. **Full frames.** The purchase path has no native rear-item frame, so the sheets compare draws over the original
   background, not whole frames.
5. **Oil and glue initial frame.** Every captured original frame is 0, consistent with the round-67 rule for this
   RNG state. The native frame was not re-checked for these purchase runs.

### Destruction overlay (task 2) status

The brief described a fitted `render::draw_explosion` in the destruction block as the default effect. The code
says otherwise, and this pass changes the record:

- **Default path (no environment flag):** the original DAT 357 fire sprite is drawn by the type-1 fireball block
  (`fire_sprite_bank`, frame from the destruction age). The fitted overlay runs only when that bank is missing
  (`if (!fire_sprite_bank && here && ahead)`, native_race_viewer.cpp near the fireball block).
- **Opt-in `MCR_DESTRUCTION_MESHES=1`:** the fitted flame was drawn inside the mesh branch, before the original
  fire sprite. This pass gates it on the same missing-bank condition, because the original sprite is drawn after
  every destruction mode. This changes only that diagnostic path, and it has no captured comparison.
- **Measured (existing captures, re-run on 2026-12-10 with `fun_laser_impact_compare.py`):** the stationary QA
  target's elimination fireball, native fixture `mcr13-r116-impact-native` against Original `mcr13-r83-original-target`,
  gives 684/10,800 RGB565 mismatches in the 120x90 region at 4 updates after elimination and 420/5,600 in the
  80x70 region at 9 updates. Both regions contain the fire-bank sprite only, with bounds equal to the original's.
- **Not established:** the remaining mismatches are not attributed. The original's object-10 sphere, the small
  debris panels and the scene-level order are not drawn in the default path, and the round-114 notes list color or
  blending residuals as unexplained. A new original destruction capture and native frame were not run in this pass.

### Missile-class projectiles (task 3) status

Not reached as a capture task. Static reading only: weapons 1, 3, 5 and 6 are drawn by the recovered 3D meshes
(`native_race_viewer.cpp`, mesh branch selected by `weapon_id` 5, 3, 1 or 6 with `sample_rows == 1`). The 3x3
white marker is reached only when that branch declines to draw (no mesh, not `can_draw`, or `sample_rows != 1`).
No pixel comparison was run in this pass, so their status is unchanged from the earlier mesh evidence.
