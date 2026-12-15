---
title: "MCR-15 Championship viewport rendering"
summary: "Adds one shared-window race view per active local Championship driver, with independent row cameras, vehicle scenes and HUD state. The pinned jump table selects three layouts for one to four local seats."
category: evidence
status: current
tags:
  - mcr-15
  - championship
  - local-multiplayer
  - rendering
  - evidence
---

# MCR-15 Championship viewport rendering

## Evidence scope

The canonical executable remains Asphalt Duell SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
This implementation uses the participant-to-camera ownership path recorded in
[MCR-15 local Championship evidence](MCR-15-LOCAL.md#split-viewport-ownership).
The prior two-player Fun scene comparison records separate 640x220 views and
the status area at the bottom of the 640x480 frame in
[MCR-13 full-frame viewport evidence](MCR-13-FULLFRAME-VIEWPORT.md). The new
[local opening matrix](MCR-15-LOCAL.md#local-opening-matrix) adds 24
isolated original launches and a registered native comparison per pair.

## Original rectangles

Observed in the pinned executable, image base `0x400000`. The setup call at
`0x42205a` reaches RVA `0x1ed10`. It decrements the count at coordinator
`+0x41000`, rejects unsigned indices above three and dispatches through
`0x41efcc`. The four little-endian addresses are `0x41ed32`, `0x41ed7a`,
`0x41edec`, `0x41edec`. The rectangle writer at RVA `0x416b0` copies
four dwords to renderer `+0x378 + 16*ordinal` and resets the previous
raster origins. Bounds below include the last column and row.

| Seats | Rectangle calls | World bounds in ordinal order |
| --- | --- | --- |
| 1 | `0x41ed5c` | (0,0)–(639,459) |
| 2 | `0x41eda8`, `0x41edd8` | (0,20)–(639,239), (0,240)–(639,459) |
| 3 or 4 | `0x41ee1b`, `0x41ee50`, `0x41ee84`, `0x41eeb4` | X 0–319 then 320–639 in each of the same two row ranges |

The second quadrant reuses the top coordinate written to the stack at
`0x41ee29`. The split paths publish width 640 or 320 and height 220 at
`+0x41068/+0x4106c`. The camera uses those dimensions at `0x42166d`
and `0x4216b4`. With three seats setup still writes all four rectangles.
The camera loop visits only mapped participants.

```sh
exe=original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x41ed10 --stop-address=0x41efcc "$exe"
objdump -s --start-address=0x41efcc --stop-address=0x41efdc "$exe"
objdump -d -M intel --start-address=0x4416b0 --stop-address=0x441701 "$exe"
```

## Implementation

`DriveScene` now renders every active local Championship row into its own
camera state and output rectangle. The selected participant row supplies the
vehicle mesh, projected car pose, course raster camera, nearby vehicles,
pickup and projectile projection, rank, lap, health, warning timers and
equipment counters. The row comes from `ChampionshipLocalInputMap`, so a
remaining local player continues to use its participant row after earlier
players are eliminated.

An early native build put status strips after both worlds, shifting the
upper world up 20 rows. It also squeezed a full 640-column scene into each
320-column target. Native now preserves rows 20–239 and 240–459, with status
strips at the outer edges. For narrow views the central 320 columns of the
scratch scene are sampled before composing the HUD. This preserves the
world's pixel aspect. The renderer assembles the views in a single
640×480 RGB565 buffer, draws each local HUD in surface coordinates and
uploads the completed surface once. The narrow strip is DAT 226.

The eight decoded participant scenes stay in the prepared renderer roster.
Each Championship viewport projects its local participant through that roster
alongside the remaining active drivers; the required primary renderer scene is
hidden while this shared path draws the cars. This keeps the participant-to-
scene row mapping stable between views.

The one-player view remains full-frame. A single surviving
human at a nonzero race row also receives a full-frame view following that
row.

Relevant source paths are `include/mcr/app/championship_viewports.hpp`,
`include/mcr/render/native_renderer.hpp`, `src/render/native_renderer.cpp`,
`src/render/native/scanline_pass.cpp`, `src/app/race/callbacks/versus.cpp`,
`src/app/race/scene/frame.cpp`, `src/app/race/scene/other_cars.cpp`,
`src/app/race/scene/compositor.cpp`, `src/app/race/scene/hud.cpp` and
`src/app/race/scene/presentation.cpp`.

## Verification and limits

The asset-free viewport ownership and layout test is
`tests/championship/viewports_test.cpp`. It checks the two-view dimensions,
preserves nonzero participant rows after elimination, and checks both quadrant
layouts and the entire 320-column world crop. It passed with:

```sh
c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude \
  tests/championship/viewports_test.cpp -o /tmp/mcr15-viewports-test
/tmp/mcr15-viewports-test
```

The [desktop runs](MCR-15-SMOKE.md) exercise the native shared-window
path with one through four local players. They establish input separation
and window continuity. The [opening comparisons](#registered-full-frames)
add frames before elimination. The [promotion replay](#promotion-replay)
checks a surviving driver's camera at tick 480 of B1 after three
eliminations on Hard.

### Decompiler cross-check

REA with Ghidra 12.2, batch
`ev_a51572475f7c5d79ad8e5f70961f9217a69585a09960e8ae3f73171e73b265bd`,
independently recovered the shared three/four branch, rectangle writer
and HUD dispatch. Private export `analysis/raw/mcr15/rea-views.json`.
At `0x43c39f..0x43c3c6` the HUD's count-three branch calls
`0x441e90` with (320,240)–(639,479) and zero. This is consistent
with a clear of the unused quadrant. The complete frame comparison now
also verifies the later draw of the map there at the sampled times.

## Status strips, labels and shared map

**Observed instructions** in the same image. REA and Ghidra 12.2
cross-checks used batches
`ev_32b4b675ddefd4e3fa1b8e7c9b081803b0e36b46811a9a9a99c907f04763db58`
and `ev_1ca6da34b00b0bcf20f5ff5e5a236f664cfedb599f7dc1d1d59bf653d9637626`.
VA addresses below use the same image base. The back buffer holds two
RGB565 pixels per four-byte pointer increment.

- `0x43b0ed..0x43b0f2` and `0x43b15f..0x43b164` load DAT 226 and 227
  into HUD `+0x2e8` and `+0x2ec`. At `0x43e10d` and `0x43e12e`, the
  full and compact health origins are respectively (161,2) and (162,3)
  relative to the strip. The original places both upper strips at y=0
  and both lower strips at y=460.
- `0x43c0cb` uses the four-entry table at `0x43c29c`. The stores to
  `+0x40/+0x44` at `0x43c0d2..0x43c17e` subtract half the map side
  with signed division. The two-seat map starts at x=10, centered on
  y=240. Three seats center it at (480,360), four at (320,240).
  The default black dividers run along y=240 and, in quadrants, x=320.
  The common surface gets one map after the dividers.
- The HUD calls `0x43d480` at `0x43cb58` and `0x43ce45`. The compact
  counter uses the label at `+0x2b0`, small digits at `+0x258` and suffix
  table at `+0x27c` (`0x43d49d..0x43d565`). Upper counters start at
  y=22. Lower counters start at y=418 for two seats and y=440 in the
  quadrants. The right column begins at x=520.
- `0x43c1a5` sets the participant label flag at `+0x56`. Check the
  countdown stores at `0x421088`, `0x421065` and `0x421037`. The names
  disappear at the second light. `0x43e170` calls `0x43ef30` for text
  width at `0x43e1bd`, `0x43f9a0` at `0x43e1f1` and `0x43ef70` at
  `0x43e253`. Mode 0 shifts each channel right by two
  (`0x43f9fd..0x43fa35`). The text has five pixels of horizontal padding.
  Glyph registration computes minimum nonempty top and maximum bottom
  at `0x43ed95..0x43ee09`. Centering uses signed division by two
  (`cdq`, `sub`, `sar` at `0x43efcb..0x43efe5`). The native code shares
  the frontend text and darkening routines.

## Registered full frames

**Observed and compared** using the [paired run IDs](MCR-15-LOCAL.md#local-opening-matrix)
and [desktop commands](../../docs/QA-HARNESS.md#championship-local-openings).
`championship_frames.py` checks both original PPM hashes at the same
tick. It requires a 640×480 frame, converts both images to RGB565 and
compares every pixel. It also reports each view, status area and map.
No translation, mask or pixel tolerance is applied.

| Setup | Ticks | Differing pixels / compared |
| --- | --- | ---: |
| One, three and four seats on Easy, Medium and Hard | 0, 360, 480 | 0 / 8,294,400 |
| Two seats on Medium and Hard | 0, 360, 480 | 0 / 1,843,200 |
| Two seats on Easy, earlier protocol | 489 | 0 / 307,200 |

The first three- and four-seat label comparisons differed at 598 and
781 pixels at tick zero. Using the registered glyph bounds moved the
baseline one row. Four-seat Medium still had 290 different pixels at
tick 480 around driver 3, whose health had fallen to 20. The scene
collected smoke from the viewed driver and then rows 1 onward, repeating
one driver and omitting row 0 in alternate views. `OpponentFleet::effect_sources`
now enumerates each row once for both plumes and Nitro, with a single
source for solo driving. Only the smoke fix was visible in these samples.
See `tests/app/native_race_hud_test.cpp` and `tests/championship/viewports_test.cpp`.

These 34 frames establish bounded agreement at the first start, including
the empty corner behind the map. Later banners, equipment changes,
different divider settings, post-elimination cameras, other courses and
physical multi-monitor transitions are outside this comparison.

## Normal finish, second start and positional sound

The [Single Player Medium runs](MCR-15-ACCOUNTING.md#single-player-medium)
supply two original event streams, nine surviving race images and three
post-race images each. The normal release desktop replay is documented in
the [harness](../../docs/QA-HARNESS.md#championship-race-ledgers).

### Original requests

For the same SHA-256 as the accounting note, the REA Ghidra batch
`ev_8a7c9b2f2b800bacc0af69b7593d7db35a7076b4bbaf52b01f5d16877965d479`
identified the countdown, lap, pickup, destruction and enqueue paths.
Batch `ev_d5d260d97ad0c1f0fe468270a2f7283f7ff6c117d7861241683e7d983fe01704`
identified the refill eligibility writer. The following addresses are VAs,
with image base `0x400000`.

- `0x420065` calls setup RVA `0xd440`. At `0x40d751..9d` it clears
  +0xabd and latches one if any of three front records (stride 24, ID
  +0x910 and multiplier +0x918) or the rear record (+0x958, +0x960)
  has nonnegative ID and positive signed multiplier. The `jl` and `jle`
  tests ignore current charges, special and extra capacity.
- `0x420685` calls RVA `0xc9f0`. At `0x40cc4c..4e` a nonfinish
  crossing branches to `0x40cd21`. A set byte requests positional key
  419 at `0x40cd58` before the equipment refill. Six eligible drivers
  cross four times, starting with pairs at ticks 399, 426 and 462.
  The other two start empty. The finish requests 362 at `0x40cca2`
  for seven places and 363 via `0x40cd58` for the last at 10770.
- `0x409d78..da7` sends key 368 with the driver's XY position and
  `0x409db2..dd5` publishes the level. Seven such wall requests at
  3856, 6874, 8998, 9213, 9300, 9938 and 10551 are distinct from the
  twelve vehicle contacts via `0x40e43e`. The shared driver pass
  emits these events once per driver. The local presentation copy
  suppresses a duplicate of its own wall request.
- Countdown 360 at 119 and 239, 361 at 359 (`0x4210a9`, `0x421032`),
  all ten [pickup requests](MCR-15-PICKUPS.md#full-race-collections)
  and the six destructions at `0x40d3d5` already agreed on the first run.
  Event IDs and ticks measure requests, independent of the host mixer.

The first desktop attempt recorded 122 requests against 153. The first
missing event was 419 at 399. The seven wall requests were also absent.
There were further impact-key differences at 6745, 7134 and 9553.
The [contact and finish tests](../../tests/fun/fun_vehicle_collision_pass_test.cpp)
exercise the shared driver path.

### First desktop frame comparison

The original writes by tick, replacing the files for 0, 360 and 480 when
race two starts. Comparing these to race one initially produced over
286,000 different pixels per frame. The desktop checker now launches
race two and attributes surviving images to the corresponding start.
The first desktop pass with 20-tick draws matched 780 and 1500. It differed
by 1407, 9017, 3949 and 2432 RGB565 pixels at 3600, 7200, 10500 and 11172.
The original used a large render stride and explicit sample requests.

The private X11 frames use the unscaled 640 × 480 game area at (0,0).
The Results and Overall Rating table regions match both originals.
The second garage's account and driver-name regions also match. The
complete screens include cursor and animated preview differences. Counts
are reported without masks. The animated course preview occupies the
256 × 128 rectangle at (332,93) in `compose_championship_menu`.

| Screen | Original vs repeat | First desktop vs original | First desktop vs repeat |
| --- | ---: | ---: | ---: |
| Results | 191 | 119 | 195 |
| Overall Rating | 152 | 152 | 0 |
| Garage | 1016 | 1399 | 596 |

### Composition clock and sound events

The Single Player Medium pair in [accounting](MCR-15-ACCOUNTING.md#single-player-medium)
uses the same verified build. After the lap and wall cue repairs, the first
different impact sound occurred at 6745. Comparing the effects generator
after each simulation update exposed an earlier difference at 4598.
The original held `0x69ccfe4c`, while the desktop held `0x23e7b904`.

REA Ghidra batch
`ev_65a9c1d6e017f6552d10850cfc225fcca025c11bb94ad115cb4c145540944c19`
identified the skid list's two clocks. VA `0x423cbb` calls RVA `0x392d0`
during view composition. The elapsed count at +0x9c80 ages the entire
list at `0x4392ef..343`. The 5000-entry limit at `0x439911..17` adds
a replacement draw at `0x439919` before the lifetime draw at `0x439962`.
Publishing scenes between requested frames expired marks early and
changed the replacement sequence. The sparse QA mode now schedules both
scene publication and presentation only at requested captures or pause.
Ordinary rendering keeps its normal cadence.

The release desktop replay through the second launch matched all 11655
effects states and the ordered event IDs and ticks (153 and 14). All nine
unmasked 640 × 480 RGB565 game frames matched. The two static tables,
account and name crops also matched. The second garage preview on an
earlier run matched native preview state 135, while the originals matched
states 193 and 161. Preview animation and cursor timing remain outside
the static comparison. No waveform, loudness or stereo match is inferred.

### Local labels, hidden car and line ordering

The [four-player Hard pair](MCR-15-ACCOUNTING.md#four-player-hard)
exposed three separate issues. REA Ghidra batches
`ev_b03750a4c4e9355ae213e0c9831f4ca5d5bb58bd59dddbe9e591291b2cb1eeef`,
`ev_27e46d500fe88fe56700aed0c000296a2f81e811f8a78ab99cc680d760551526`
and `ev_6bb8838d0f8288e5b452cb6a0913b6fbe4e92bacfbd6d9df687f214732d33590`
identified the following paths. Addresses below are VAs.

- `0x43c1a5` initializes the label latch. The second countdown threshold
  clears it at `0x421065` (tick 239). The stage changes to -1 at
  `0x421154` (tick 1199) without setting it again. At `0x43cfb7`
  the HUD reads that latch. Deriving the label from the lamp mask
  restored dark name plates after the lights disappeared. Using the
  existing session latch yielded eight matching frames out of nine.
- At tick 3600, 311 remaining differences had the same value `0x045e`
  in the lower-left view. The update at `0x420b1d..4a` increments
  the per-seat opacity by four, capped at 255, or subtracts eight
  from nonnegative opacity according to the last draw's flag.
  `0x421880..8b` obtains that flag from RVA `0x23c50`. The subject's
  angle words and packed color reach RVA `0x39030` at `0x4242dd`.
  The mesh color comes from `0x41fd21` and `0x41fe19..29`.
  Only a clear vehicle span byte (+0x2d0) at `0x42433e..70` allows
  projection at RVA `0x388e0` and the bounds test at RVA `0x38f70`.
  Positive opacity can still submit the previous mesh at `0x4218b3`.
- `0x423709..10` sets up the view and the two polygons. The seven XYZ
  triples at `0x4390a1..176` truncate after scaling by 256. The transform
  rotates about Y, X and Z, adding a quarter turn to heading, then
  composes the camera basis and converts to signed 8.8. RVA `0x389b0`
  retains fractional X and floors inverted Y. The [earlier solo study](MCR-11-1-HUD-FULL-FRAME.md)
  established the half-open spans at RVA `0x38b40`. Each masked
  RGB565 sum uses weights alpha and 255 minus alpha, shifted by eight.
  The local port caches geometry by seat. Multiple simultaneously hidden
  subjects may share the original scene buffer and remain unverified.
- The other 30 pixels formed two 15-pixel segments in different cameras.
  VA `0x4243ce..400` processes subtype 3 in the signed depth list
  (+0x1ac04), calling RVA `0x37750`. The port previously drew into the
  background before every vehicle. It now submits these segments to
  the existing scene queue using the [tested projection and pixel walk](MCR-13-LASER-PRESENTATION.md).
  General equal-depth order and course visibility clipping remain open.

The release desktop replay of the four-player Hard pair matched all nine
game frames after those repairs, including all 307200 pixels at tick 3600.
It also matched 11551 effects states, 304 and 12 sound events, and the
static panel regions. The X11 window ID stayed constant. The synthetic
[overlap test](../../tests/render/native_renderer_ghosting_test.cpp)
samples the lit material first, then places the line behind and ahead of
that surface. Its first expected color incorrectly assumed pure blue.

### Ground sprites

The Single Player Hard second launch differed in 15 pixels at tick 480.
A coin covered the roof of a passing car at (202–206, 240–243).
REA Ghidra batch
`ev_387f91889ecc6b32590f1cd6b4f2490c217a6fe48b0a17851afdd40c78779c3d`
and the instructions distinguish the sort flag from the numerical bias.
VA `0x420ef6` calls RVA `0xfb10`. At `0x40fb27` EBX is zeroed.
`0x40fbdb..de` writes BL to +0xe and one to +0x19. The latter adds
10000 to the depth at `0x423a74..7b`, but `0x4246de..e2` tests +0xe
and `0x424750..59` prepends unflagged sprites to +0x1ac0c. RVA `0x23c50`
draws this list after shadows, before the ribbon pass and sorted bodies.
This supersedes the previous assumption that a biased key alone places
these sprites in the sorted queue.

A diagnostic build with that list separated matched nine frames of
Single Player Hard and retained the four-player Hard match. In two-player
Easy it reduced the last frame from 148 to eight different pixels.
Tick 7200 still had 18 different pixels. Both frames failed at that stage.

### Wheel-angle rounding

Ghidra batches
`ev_676dfe266917517fa37670c8d83c6bb77f95a1105bc32002d519ff218958008c`
and
`ev_77aa9da694f04f7fe512f4dac7d11916a2bef446df6893126df9b12935b5e516`
resolve the live producer, consumer and ghost writer. In the pinned EXE,
VA `0x40bb86..c3` divides +0x778 by the stored 1.3f and +0x790 by 2.
Both divide again by the binary32 constant 3.141592502593994 at
`0x45c3d8`, multiply by 255.99989318847656 at `0x45c4f8`, truncate and
retain the low byte. The [ghost writer](FRONTEND-GHOST.md) at
`0x40ea96..d3` uses 2 for both inputs. At `0x424237..5c` the live
consumer multiplies the two unsigned bytes by 0.02454369142651558f
from `0x45cfa8` and stores binary32 results.

The [shared codec](../../include/mcr/formats/asphalt_duell_angle.hpp)
keeps this separate from body heading. In the regression, spin
`0x1.2d97dp-4` gives byte 3. The next binary32 pi approximation
gave 2. With the codec change the same two-player Easy replay
matched both full RGB565 frames, including the wheel pixels in both
cameras. All nine frames in each of two-player Easy, four-player Hard
and Single Player Hard matched in a diagnostic native build. The test
samples selected frames and does not cover every angle or vehicle.

## Release replays after the precision changes

### Smoke at equal depth

The first release candidate
`f662555504630f7651daf0efaec56319c52a976db9463822ef773a348286d676`
matched 14 of 15 cases. Local two-player Hard at tick 11101 differed at
38 pixels, 19 in each camera. Replaying with
`37b7a2659f12f63a45961d24aad88c5daeefd205693f7de85aaa5b85b0b806cb`
reproduced it. Two low-health plumes at animation frames 7 and 8 both
had key 13779 + 10000 = 23779. Reversing their order once at the
shared queue removed all 38 differences in a diagnostic replay.

In the pinned executable, RVA `0x24610` merges signed keys at VA
`0x424702..08` and `0x42481d..25` (`cmp` / `jge`). Equal keys pick
the later record first in both merges. See Ghidra batch
`ev_387f91889ecc6b32590f1cd6b4f2490c217a6fe48b0a17851afdd40c78779c3d`.
The deferred [plume emitter](../../src/app/race/scene/effects.cpp)
now preserves emission order for the shared queue. Previously both
passes reversed it. The standalone pass keeps its own depth sort.
This comparison tests one type of tie. Other equal-depth object
combinations remain open.

### Corrected release

The same profile and per-seat masks were replayed in the regular release
executable, SHA-256
`18f937a3a936419bb7d64eeba176856b72dd6437ef301a566a9adb3b95a64a32`,
using the [scripted desktop check](../../docs/QA-HARNESS.md#championship-race-ledgers).
Each passing row below includes one unchanged native X11 window, both
results tables and the next garage's account region. Frame totals cover
unmasked 640×480 RGB565 comparisons. The event counts are ordered sound
requests by tick and ID. They do not establish audible output.

| Humans | Difficulty | Frames | Effect updates | Race 1 sounds | Race 2 sounds |
| --- | --- | ---: | ---: | ---: | ---: |
| Single | Easy | 9/9 | 11848 | 210 | 13 |
| Single | Medium | 9/9 | 11655 | 153 | 14 |
| Single | Hard | 9/9 | 11675 | 397 | 13 |
| Local 1 | Easy | 9/9 | 11848 | 210 | 13 |
| Local 1 | Medium | 9/9 | 11655 | 153 | 14 |
| Local 1 | Hard | 9/9 | 11675 | 397 | 13 |
| Local 2 | Easy | 9/9 | 12005 | 229 | 12 |
| Local 2 | Medium | 9/9 | 11737 | 137 | 8 |
| Local 2 | Hard | 9/9 | 11584 | 329 | 9 |
| Local 3 | Easy | 9/9 | 11888 | 195 | 9 |
| Local 3 | Medium | 9/9 | 11679 | 94 | 11 |
| Local 3 | Hard | 9/9 | 11698 | 349 | 11 |
| Local 4 | Easy | 9/9 | 11988 | 210 | 9 |
| Local 4 | Medium | 9/9 | 11682 | 79 | 8 |
| Local 4 | Hard | 9/9 | 11551 | 304 | 12 |

## Four-player destruction and attached effects

The Easy local input-only pair `20261213T225406Z-399052` and
`20261213T230123Z-414639` uses the
[event schedule](../../analysis/qa_harness/championship_ledger.py)
on course 0. All 11,988 samples passed the 328-field circuit comparison
through the first settlement and the next start. The largest continuous
error was 2.2737367544323206 × 10⁻¹³ in row 6 Y at tick 6784.
Discrete fields and the order of 295 gameplay draws agreed. The
[contact and timer checks](MCR-15-PICKUPS.md#four-local-drivers-at-contact-and-expiry)
describe the pickup cases.

The first desktop comparison matched 36 of 39 unmasked frames. Three
differences were confined to the upper left viewport. An independent
scene diagnostic, `20261214T001113Z-522876`, recorded the sorted scene
buckets, particles and effect pool. Its 39 frame buffers, circuit ledger
and RNG channel agree byte for byte with the first capture. The extended
instrumentation differs in other channels, so this diagnostic is
separate from the strict pair.

| First race tick | First mismatch count | After debris ordering | After camera publication |
| --- | ---: | ---: | ---: |
| 1953 | 40 | 0 | 0 |
| 5867 | 72 | 0 | 0 |
| 5868 | 262 | 262 | 0 |

**Debris.** On the first destruction tick, seven overlapping pieces have
the same signed key. In the original type-0 queue, slots 13 down to 7
share −32679 at tick 1953 and slots 12 down to 6 share −66914 at tick
5867. Native submitted them in ascending order. The comparisons in
`FUN_00424610` at `0x424702..0x424708` and `0x42481d..0x424825`
select the right run on equality. See also the [plume control](#smoke-at-equal-depth).
The deferred path in [debris.cpp](../../src/app/race/scene/debris.cpp)
retains submission order. The [renderer](../../src/render/native_renderer.cpp)
reverses that sequence once before the common stable depth sort.
Face order within a piece is independent. This exercises two specific
ties and leaves other cross-type ties open.

**Position of attached effects.** Tick 5868 has distinct fragment depths.
Two slot-11 records attached to row 3 had keys −57184 and −57126 in
the original. Native used −56896 and −56838. The two slot-14 explosion
keys already agreed. The 262 differing pixels lay in X 77–107 and Y
114–137 of the 640×480 display. Both slot-11 sprites intersect that area.

The mesh pass skips inactive cars before the effects are submitted
(`0x420ec3..0x420f5f`). Later in the same frame, `FUN_004215c0`
walks the [local view map](MCR-15-LOCAL.md#split-viewport-ownership)
at `0x421610..0x421638`. The QWORD loads, DWORD centre multiply and
DWORD store at `0x421646..0x42165d` refresh each mapped car's
`+0xb68` regardless of activity. Its attached effects use that anchor
on the next frame. The previous implementation updated only row 0
after destruction. [RaceDrivers](../../src/simulation/race_driver.cpp)
now uses the [same coordinate calculation](../../include/mcr/simulation/original_camera_anchor.hpp)
as the camera for every human row. A destroyed CPU keeps its last
mesh anchor. The asset-free test deliberately places a CPU in row 0.

The focused candidate
`38d5fced39da92a89f193e6c1d44c8851ed4562b12de0d1bc7179b124e2d0de3`
matched all 39 frames, all 11,988 cosmetic states and 210 then 9 ordered
sound requests. The native X11 window ID remained unchanged. This
comparison covers the captured event frames. The continuous images
between them and the audible mix are separate questions.

## Pointer at the screen edge

The four-player Hard promotion first failed on the disqualification
notices for Bravo and Delta and on the League B notice. The two originals
had respectively 1/2, 0/1 and 0/2 unexplained pixels on the last scanline
after fitting the cursor phase. The 21 two-player Easy panels passed.
Removing that scanline from the measurement would also hide real panel
errors. The tests still include the entire surface.

### Instructions on the pinned executable

* RVA `0x29380` subtracts the hotspot and stores the draw coordinates at
  `0x4293ac..0x4293b8`. It clamps the rectangle used to save the underlay
  at `0x4293be..0x4293e5` and passes the original coordinates to the
  sprite routine at `0x429429`. It publishes the clamped coordinates at
  `0x429444..0x42944a` after drawing.
* RVA `0x3f3a0` selects the frame by remainder at `0x43f3d9`, checks the
  signed row bounds at `0x43f429..0x43f432` and takes the fast path only
  for `left >= 0 && left + width < surface_width` at
  `0x43f438..0x43f44b`. In the other branch, `0x43f5c5..0x43f5d8`
  checks each destination x. Translucent pixels read the background at
  `[ebp]` at `0x43f601` and write the mixed colour at `[ebp + edi*2]`
  at `0x43f6c5`. The read is from column zero. An opaque entry skips
  the mix.
* The front surface retained its background at x 639 and y 479 in
  these Wine observations. An exclusive rectangle ending at width
  and height minus one is an inference from `0x4414d9..0x4414da` and
  the surface update ending at `0x44168d`. This is a rule for the
  visible [pointer](../../include/mcr/render/frontend_pointer.hpp),
  independent of the sprite routine's internal bounds.

### Separate positioning controls

Three headless runs used the ordinary executable without a QA shim.
Each passed the private display checks. They stopped at the scheduled
145-second timeout (124). On the English menu, each stationary position
was sampled ten times at 95 ms intervals. Moving to (300, 200) at 123 s
gave a clean reference for these tiles at 128 s. The first attempt
`20261214T021058Z-742386` never reached the intended screen.

| Run | Burst starts in seconds | Coordinates in order | Visible samples | Differing pixels before | After |
| --- | --- | --- | --- | --- | --- |
| `20261214T021448Z-749941` | 103, 111, 119 | (320,457), (618,200), (630,471) | 8, 3, 3 | 7, 136, 59 | 0, 0, 0 |
| `20261214T021959Z-759177` | 101, 107, 113, 119 | (618,200), (630,471), (607,200), (608,200) | 3, 5, 6, 0 | 125, 91, 0, 0 | 0, 0, 0, 0 |
| `20261214T022409Z-766575` | 103, 111, 119 | (608,200) throughout | 3, 3, 2 | 144, 128, 86 | 0, 0, 0 |

The 95 s burst of the second run crossed a background transition.
Five frames differed at 736 pixels apiece and all ten are excluded.
Of the remaining 100 frames, 64 showed only background. In the 36 visible
samples the old rule left 776 differing pixels. Forcing row-origin
blending one column too early would introduce 256 differences at x 607.
The [compiled preview](../../tools/frontend_preview_states.cpp)
(`369245fecd030cebbfbaae11925bded3d76d509d12a11d64107fb29498f6d5d7`)
reproduced the visible portions of all 100 tiles. Each sample can match
the background or one complete DAT 139 phase. This does not test clock
synchronization, the content of a hidden buffer or another video driver.

### Promotion replay

Before the edge correction all 21 two-seat Easy panels passed.
Three of 24 four-seat Hard panels failed with the pointer at (320,457).
After fitting whole pointer phases, the primary and repeat differed from
the compositor by 1 and 2 pixels on Bravo's dismissal, 0 and 1 on Delta's
and 0 and 2 on the promotion panel. All were inside the pointer tile.
The [comparison](../qa_harness/championship_frames.py) also permits live
text in the transparent area only where all 16 phases leave it unchanged
**and** both originals and the native panel have identical RGB565 values.

With native SHA-256
`3976c25daad98d39e4461d0d8bddf18d3882fd8e4314f0dcdf99c206abac81e9`,
fresh desktop runs matched 21/21 and 24/24 complete panels under this
rule. Both comparisons include the start of B at tick 480 with no
registration or mask on the race image. Original pairs were
`20261213T231341Z-437990` and `20261214T003046Z-560567` for Easy,
`20261213T222450Z-332493` and `20261213T234945Z-487985` for Hard.

## Later starts and the shared scene

The offsets below use the executable and DAT hashes at the top of this
note, image base `0x400000`. The second instruction review used both
objdump and REA with Ghidra. The local export
`scene40-rea.json` contains 12 instruction records, SHA-256
`8cdf6707c44381fdadfd80804194ea51f5f96d11f4f3fb75d703a07b8644449e`.
The object numbers below are DAT 357 descriptor IDs. Their loaded
type-1 slot numbers depend on the earlier entries in that resource.

### Setup

* RVA `0x24ca0` sign-extends the ID at `0x424ceb..0x424cf4`.
  For type 1 it passes descriptor byte 3 to RVA `0x24de0` at
  `0x424da6..0x424dbb`. It saves the returned slot as a word at
  renderer `+0x1acc4 + id*2` (`0x424dc0`). The callee stores the
  object at `+0x1aa6c + slot*4` (`0x424e92`), initializes it at
  `0x424eb6`, calls RVA `0x1410` at `0x424ee4` and advances the slot
  counter at `0x424efa..0x424f04`. The BM15 word after the magic
  becomes object `+0x6a` at `0x401431..0x401439`.
* The renderer starts at coordinator `+0x843c`. Thus `+0x231de` in
  RVA `0x1fce0` is the slot for [ID 111](FUN-TRACK-WORLD-MAPPING.md),
  slot 12, offset 142829, 23 frames. At `0x41ff13` ESI starts at
  car zero plus `0x9fc` and advances by `0xbb8` at `0x41ffb4`.
  `0x41ff62..0x41ff86` writes the signed slot, the object's `+0x74`
  dword and its sign-extended frame count to car `+0x300`, `+0x304`
  and `+0x308`. Signed `jle` at `0x41ff8c` retains counts up to ten.
  The larger value becomes ten at `0x41ff8e`. The emitter skips a
  nonpositive count at `0x40bf69..0x40bf7d`. This explains the ten
  samples in the [earlier model-7 dump](MCR-13-NITRO-FLAME-EMITTER.md).
* `0x41ffd2..0x41ffeb` selects ID 160 via `+0x23240`, slot 25,
  offset 1124481, two frames. It sets `+0x41070` to −1 when the
  signed count at `+0x7cd0` is nonpositive.

### Emission and sorting

RVA `0x215c0` calls RVA `0x20e80` once at `0x4215de`, before the
per-view call to RVA `0x23a20` at `0x4215f5`. The loop at
`0x420eb3..0x420ed7` visits rows in order from `+0x234b8` with stride
`0xbb8`, calling RVA `0xb9c0` at `0x420ec3`. Debris, objects,
effects and lamps follow at `0x420ee0`, `0x420ef6`, `0x420f5f` and
`0x420fa1`. Cameras therefore project a shared sequence of world
samples. Drawing the flame anew for each view consumed extra RNG.

With positive `+0x874` and nonzero `+0x795` (`0x40be41..0x40be57`),
the nozzle transform at `0x40beed..0x40bf63` steps its index by 16
**before** reading `+0x55c` through `+0x568`. The first row is at
`+0x56c`, the rotation saved during movement at `0x409404..0x40948c`.
Translation comes from current position. A turn or displacement during
contact can leave these at different phases. The native code shares
`original_movement_rotation` with checkpoint probes and attached effects.
The RNG call at `0x40bfda` occurs three times per sample. At the
canonical count each active boosted row consumes 60 calls.

At `0x40c03e..0x40c06e` the sprite slot selects a renderer object.
`0x40c09c..0x40c0c3` uses the car's layer at `+0x7b8`, writes frame
byte `+0x18`, enables the sorted list at `+0x0e` and clears bias
`+0x19`. The lamp submissions at RVA `0x21170` have a different bias.
Stages 1 and 2 use the first point of each 36-byte gantry record, 2
also uses the second and stages above 2 use the third. Calls to RVA
`0x24540` at `0x4211c1`, `0x4211ee` and `0x42121b` use layer −1,
frames 0, 0 and 1, sorted and biased. See stores at `0x4245a7`,
`0x4245bd`, `0x4245d7` and `0x4245f1`. Only flagged records add
10000 to projected depth at `0x423a74..0x423a7b`.
[RaceCompositor](../../src/app/race/scene/effects.cpp) orders both
with the other sprites. Saturating the original 1000-entry array
(`0x40c04a`, `0x424546`) is outside these checks.

### Shadow visibility

RVA `0x23c50` calls RVA `0x138d0` at `0x423d66` and `0x423e64`.
The quad has its own bounds checks at `0x413974..0x4139be` before
submission through RVA `0x13a10` at `0x423db7` and `0x423eb5`.
The native opponent path used to discard a shadow when the body missed
the screen. In solo race 54 row 4 had a body right edge of zero and a
shadow reaching x 2.17. In race 80 row 3 had the same body edge and a
shadow reaching 1.97. The missing 19 and 4 pixels respectively had
RGB565 value `0x2124`. The [projection code](../../src/app/race/scene/projection.cpp)
now prepares visibility runs for a shadow independently, shared by
the displayed car, opponents and the diagnostic ghost. The
[renderer regression](../../tests/render/native_renderer_ghosting_test.cpp)
submits and clears a two-column shadow with no visible body.

### Diagnostic replays of the first differences

These are **prepared** checks of the 640×480 RGB565 image at tick
480. The first two long captures stopped after 79 and 74 settlements
respectively. The diagnostic used the retained starts, a saved native
launch descriptor and the recorded keys. It initialized the process
cosmetic state from the previous race's last word before setup. It
made no changes after starting the race. These tests isolate the
renderer and cannot establish continuity across races.

| Route and race numbers | Earlier differing pixels, in order | After | Change tested |
| --- | --- | --- | --- |
| Solo 62, 66, 67, 69, 70, 71, 72, 76, 77 | 1013, 615, 1680, 458, 966, 2292, 2196, 1503, 1925 | 0 each | Shared Nitro and saved movement matrix |
| Solo 54, 80 | 19, 4 | 0 each | Independent shadow clipping |
| Two seats 12, 17 | 4, 68 | 0 each | Gantry depth |
| Two seats 19, 62, 71 | 1413, 18, 2260 | 0 each | Shared Nitro |

The movement change alone removed residuals of 683, 145, 741 and
836 pixels in solo races 67, 69, 70 and 71. The cosmetic word matched
at 480 in every row. The last diagnostic executable had SHA-256
`6d4dec987623946ab192e5e8a8a491c73ce8a4976f4b3f8ac00d202c632bb813`.
It repeated solo 67 and 71 with the new shadow path, plus the last
three table rows. The [emitter tests](../../tests/fun/fun_nitro_flame_emitter_test.cpp)
exercise counts 0, 1, 9, 10, 11, 23 and −1. Two boosting cars consume
120 draws on the canonical bank and 24 on a synthetic two-frame bank.

### Continuous solo replay

The review build's full solo desktop replay matched both original
recordings for all 167 post-race and promotion panels and all 80
pre-race menus under the cursor and preview policy. The unmasked
race-frame comparison passed 71 of 80 frames. The nine divergent
frames had 284 to 2,196 differing pixels in the world region, with
zero differences in the map or status strip. The differences surround
the Nitro sprites. All 80 native race captures were byte-identical
to the earlier native desktop replay on the same executable.

The first differing frame was race 62, course 31, tick 480, with
825 changed pixels. A second discrepancy on race 71, course 35,
covered 2,196 pixels. Two prepared replays linked from the review
build's libraries matched both frames exactly when they started each
race with the observed prior cosmetic RNG word. Those controls
exercise the existing renderer with a supplied starting state. The
continuous run carries cosmetic state between races without a
supplied word and retains the visual differences.

A headless diagnostic ran the same driving inputs with the production
skid pool and a persistent cosmetic generator. Its start, capture and
finish checkpoints matched through race 12. A prepared replay using
the full renderer then located a difference inside race 13 at tick
7659. At the preceding tick both held cosmetic word `1139618106`.
The original made 12 draws at the next step, including five skid
replacements and their five lifetimes (`0x439919` and `0x439962`)
and two low-health draws (`0x40b770`). The native word advanced by
13 draws. A stage probe linked from the review build isolated the extra
draw to row 7's barrier spark, before the two low-health draws and the
five skid allocations. It advanced the word from `1139618106` to
`3374347029`. Both original recordings skip the barrier draw while
agreeing with the native ledgers on row 7's coordinates, velocity,
heading, health and damage source at ticks 7656–7661. All three ledgers
record 82 to 72 health and source 7 at tick 7659.

REA's Ghidra provider read the pinned executable's barrier routine
`FUN_00409650` (RVA `0x9650`). Its RNG call at `0x409b50` follows
the speed comparison at `0x409a90` and signed cooldown comparison at
`0x409aa7..0x409aa9`. The retained ledgers do not expose the original
row's cooldown at that call. The precise condition behind the different
spark eligibility remains unverified. The raw instruction evidence is
kept locally in `analysis/raw/mcr15/season24/rea-barrier69.json`.

A separate prepared pair of races 61 and 62 matched every recorded
cosmetic word when seeded once before race 61. The uninterrupted
season carries the barrier discrepancy into later Nitro frames.

### Signed speed in the spark guard

The native stage probe at race 13 tick 7659 records row 7 with speed
magnitude `2.45307` and `speed_negative == true`. The original's
`+0x730` carries that sign after a steered full-grip update. Native
stores the magnitude and sign separately. The spark branch checked
only the magnitude. REA's instruction path at `0x409a90..0x409aa9`
requires signed speed greater than one and a negative cooldown.
Twenty-seven prepared x86 checks confirm the comparison on speeds
around zero and one, both signs, and cooldowns −1, 0 and 1.

The corrected native guard also requires `!speed_negative`. The
asset-free `original-physics` regression compares otherwise identical
forward and reverse barrier states. Both retain the same damage and
collision response. Only the forward case consumes a spark draw.
The test fails at the reverse spark assertion when linked to the
previous contact object and passes with the corrected implementation.

An isolated 80-race replay using the corrected contact implementation
reached the original cosmetic word `2267403174` at tick 7659 and
`2643013217` at the end of race 13. All 240 start, capture and finish
words matched each of the two original recordings. Its complete input
and result journal was byte-identical to the verified solo route.
The isolated executable SHA-256 is
`2f4083ca8665f7ac2ec53620f9dcdbf4bedac33f9bf55eb45097ad0ecf7ad905`.
The production desktop comparison and broader validation remain
separate checks. The private report is
`analysis/raw/mcr15/season24/cosmetics72-check.json`.
The local diagnostic inputs and reports are under
`analysis/raw/mcr15/season24/medium40-diagnostic/spark-guard71.*`
and `analysis/raw/mcr15/season24/cosmetics72-*`.

### Two-seat desktop replays

The review build completed the winning and losing two-seat seasons.
Their screenshot comparisons matched all settlement, promotion and
dismissal panels in both runs.

| Route | Matching post-race panels | Matching pre-race menus | Matching race frames |
| --- | ---: | ---: | ---: |
| Solo win | 167 / 167 | 80 / 80 | 71 / 80 |
| Two-seat win | 168 / 168 | 150 / 160 | 71 / 80 |
| Two-seat defeat | 169 / 169 | 150 / 160 | 71 / 80 |

The ten menu differences in each two-seat run were the second
driver's [rank readout in League H](MCR-15-PROGRESSION.md#rank-display-in-the-local-moon-menu).
The same nine race numbers differed in both two-seat runs.
They were 19, 41, 45, 53, 65, 66, 76, 77 and 79. Differences ranged
from 3 to 1,504 pixels on the full view and did not affect the
status strips. Some differences intersect the shared-map rectangle.
These comparisons retain all changed pixels and report the full
frame divergences.

### Four-seat desktop replay

The Easy loss route matched all 80 sampled race frames and 171
results, rating, promotion and dismissal panels against independent
original recordings `20261214T130842Z-1215016` and
`20261214T192527Z-1478337`. The pre-race comparison matched 290 of 320
menus under the existing cursor and preview phase policy. Each of
the other 30 differences was confined to the Rank value for a driver
in local seats two through four on Moon. The credits, points, names
and course preview matched under the same policy. The private audit is
`analysis/raw/mcr15/candidate95/race69-owner-immunity-trial/four-release-desktop-rank-audit.json`.

### Three-seat desktop replay

The owner-immunity release and the primary original
`20261214T195317Z-1507863` supplied 80 tick-480 frame pairs. The status
strips and map matched across all 80 samples. The full-frame RGB565
comparison at matching coordinates found 67 to 3,106 differing
pixels per sample out of 307,200. This includes the single surviving
viewport on Moon. The first 13 sampled frames of the independent
original run also matched the primary original. These results
bound the initial visual comparison. The private report is
`analysis/raw/mcr15/candidate95/race69-owner-immunity-trial/three-release-visual-prefix-audit.json`.

## Next course preview

The [two-race ledger](../../docs/QA-HARNESS.md#championship-race-ledgers)
always advances from A1 to A2. The menu preview at (332,93) covers
256×128 pixels. Across the 15 difficulty and player combinations, the
four-seat Easy events case and solo seed 10041, all 51 captures
(two originals and one desktop per case) matched a whole A2 RGB565
animation frame. The [preview tool](../../tools/frontend_preview_states.cpp)
first used a direct preview index (SHA-256
`e8cf72b4ba1e7a5cb998e978cd51dc503d1be0565b0521258d087fae444f8673`).
A rerun through the production selector for one-based race 2 reproduced
all 51 matches with SHA-256
`bc7b46a118557ce6f731b8d419462f6de8baec470e903783da32a9f43ac17709`.
The selector rejected race numbers 0, 81, −1 and a trailing suffix.
The check retained all raw totals. The negative control substituted
the previous course A1 and minimized over its 256 complete frames.
Each of the 17 native panels still differed at 32,500 pixels.

For seed 10041 both originals matched reverse phase 98. The desktop
matched reverse phase 14. The raw 682-pixel difference became zero
after choosing those complete states. Some frames repeat across adjacent
phases. The [checker](../qa_harness/championship_frames.py) reports
the number of exact states and the first minimum. It tests selection
and pixels, leaving wall-clock synchronization open.

## Full panels at the first settlement

**Observed.** The short [ledger replays](../../docs/QA-HARNESS.md#championship-race-ledgers)
supply three separate 640×480 RGB565 panels per case. The
`mcr.championship-panels.v1` checker reads the two original click logs
and the completed desktop report. Each original screenshot precedes
the click, so its pointer is still at the previous control. The
two-player case exposed an initial checker error. It expected just
one Start click after the rating. The checker now requires one per
human and uses the first driver's next menu in this comparison.
The [full seasons](MCR-15-SEASONS.md) separately exercise later turns.

All 54 panel comparisons passed with two original screens and one
native screen each. These are ranges of pixel differences across the
18 cases before matching the complete animation states. The last
column is the maximum number of pixels left over anywhere on screen
after [cursor registration](#pointer-at-the-screen-edge) and, for
the menu, [course registration](#next-course-preview).

| Screen | Original against repeat | Original against native | Repeat against native | Residual |
| --- | ---: | ---: | ---: | ---: |
| Results | 0–204 | 0–202 | 0–196 | 0 |
| Overall Rating | 0–202 | 0–202 | 95–205 | 0 |
| First driver's next menu | 50–1060 | 240–1404 | 188–1422 | 0 |

This first pass used stored native captures from four builds. The
preview compositor has the second SHA-256 in the preceding section.

| Cases | Executable SHA-256 |
| --- | --- |
| 15 standard difficulty and roster pairs | `18f937a3a936419bb7d64eeba176856b72dd6437ef301a566a9adb3b95a64a32` |
| Single Player Easy seed 10041 | `696c5af80af1957b7d329612064db760919c2d1b720267d0a32ba459ea1f4afe` |
| Four-player Easy event samples | `3976c25daad98d39e4461d0d8bddf18d3882fd8e4314f0dcdf99c206abac81e9` |
| Single Player Easy seed 20000 | `611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d` |

The last case reused original runs `20261213T202416Z-99770` and
`20261213T202714Z-104682`. Its nine registered race frames also
matched exactly. The first launch had 150 audio events and the next
had 12 through tick 480. Event IDs and ticks matched in order.

The [review build](MCR-15-SMOKE.md#release-without-diagnostic-switches)
then repeated all 18 cases with executable SHA-256
`611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d`.
The two original recordings per case stayed the same. This run passed
all 54 complete panels, all 197 registered race frames, and all 36
audio event comparisons with 4,187 requests in total. Those audio
checks compare logged requests. They do not measure continuous playback.
The preview compositor SHA-256 was
`bc7b46a118557ce6f731b8d419462f6de8baec470e903783da32a9f43ac17709`.
