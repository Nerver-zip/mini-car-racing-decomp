---
title: "MCR-15 Moon course and vehicle physics findings"
summary: "Pinned-build course-resource mapping, Moon theme identification, and the theme-5 vehicle setup branch, with native implementation scope and runtime gaps."
category: evidence
status: in-progress
tags:
  - mcr-15
  - championship
  - moon
  - physics
  - evidence
---

# MCR-15 Moon course and vehicle physics findings

## Reference and method

The canonical `AsphaltDuell.exe` SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and the
DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
Executable statements below were checked against the pinned x86 instructions.
The ignored local script
`analysis/raw/mcr15/moon/inspect_moon_assets.py` decodes the DAT index and
course header, checkpoint tail, metadata and interactive prefix records using
the offsets in `decode_asphalt_duell_course_payload`.

The paired original DAT 35 launches below use a prepared League H save.
The later [uninterrupted solo recording](MCR-15-SEASONS.md#original-observations)
reached H by qualifying in G on the same run and continued through H10.

## Course selection and resource identity

`FUN_0044ed60` (RVA `0x4ed60`) selects the first dword of one 12-byte record in
the table at VA `0x46cbb8`. The setup path at `0x41adcb..0x41ade2` passes the
league and race index to this lookup. For ordinary course selectors 1, 5 and
6, the selected ID is copied through bundle field `+0x364` into coordinator
`+0x414b0` at `0x422074..0x42207a`. The loader then reads that selected
resource and passes its buffer to `FUN_0044c6f0` (`0x41e647..0x41e689`). The
call chain is also described in
[MCR-15 setup evidence](MCR-15-SETUP.md#course-selection-through-the-loader).

Static table decoding gives League H, league index 7, course IDs 35 through
39 in its first five race slots. Those records select preview overlays DAT
87 through 91 and landscape DAT 107. The latter mapping describes the menu
preview only. The race lookup selects IDs 35 through 39.

The ignored asset probe reads all five canonical course payloads and observes
theme value 5 in metadata word 40 for every payload. The parser also obtains
checkpoint tails and active geometry for every resource:

| DAT course | Theme | Checkpoints required | Checkpoint segments | Interactive records |
| ---: | ---: | ---: | ---: | --- |
| 35 | 5 | 5 | 158 | 4 green boosters |
| 36 | 5 | 2 | 124 | none |
| 37 | 5 | 1 | 131 | none |
| 38 | 5 | 3 | 163 | 3 green boosters, 1 red booster |
| 39 | 5 | 6 | 228 | 6 green boosters |

This confirms the five payloads are structurally distinct playable-course
records and identify theme 5. It does not prove the original loader reaches
them from a naturally earned promotion. The earlier [menu preview](FRONTEND-LOAD-CHAMPIONSHIP.md#game-menu-picture-and-the-moon-league)
used injected state.

The native diagnostic viewer bounds `--course` to resources 0..34 and
`--sandbox-course` to 41..51 (`src/app/race/options.cpp`). Its course loader
accepts an explicit DAT resource ID, then decodes the course payload. A census
of those existing candidate resources shows that none has theme 5. Only DAT
35..39 among resources 0..39 and 41..51 do. Preserve the existing diagnostic
selector bounds. The Championship route passes the table-selected IDs
35..39 directly to the common course loader.

Reproduce the local archive/header decode with:

```sh
python3 analysis/raw/mcr15/moon/inspect_moon_assets.py
python3 analysis/raw/mcr15/moon/course_theme_census.py
```

## Theme-5 vehicle initialization

`FUN_0040d440` (RVA `0xd440`) is called from the per-participant setup loop in
`FUN_0041fce0` at VA `0x420065`. That loop checks the configured active-driver
count at `0x420014..0x42001c`, visits each driver record in `0xbb8`-byte steps
at `0x42003f..0x4200b7`, and calls the setup routine for each. Championship
selectors 1 and 5, as well as Versus selector 6, enter this shared setup route
through `FUN_00421f10`; the
current setup-path evidence records the associated boundary at
[MCR-15 setup](MCR-15-SETUP.md#new-and-loaded-participant-state). The theme
adjustment is not limited to one vehicle model.

The instructions in `FUN_0040d440` establish these theme-5 changes after
model and upgrade values are present:

| Field | Original value source | Theme-5 operation | Instructions |
| --- | --- | --- | --- |
| `+0x8bc` mass scale | `FUN_0044d750`, `0x44d750..0x44d766` | selects `0.2f` from VA `0x45c4ec` instead of ordinary `0.6f` at `0x45d9a4` | calls at `0x40d45e`, store at `0x40d463` |
| `+0x8c0` gravity scale | `FUN_0044d770`, `0x44d770..0x44d776` | remains `5.0f` from VA `0x45c384` | call at `0x40d46f`, store at `0x40d47a` |
| `+0x848` top speed | model table plus motor upgrades | divide by `2.0` | theme compare and divide at `0x40d480..0x40d4a3`; constant at `0x45c3f0` |
| `+0x850` drag | model table | divide by `3.0` | `0x40d4a3..0x40d4af`; constant at `0x45c570` |
| `+0x858` rolling resistance | model table | divide by `4.0` | `0x40d4b5..0x40d4c1`; constant at `0x45c400` |
| `+0x860` lateral acceleration limit | initialized and upgraded from the model's acceleration | transient division by four, then overwritten from upgraded `+0x868` | `0x40d4c7..0x40d4d3`, `0x40d696..0x40d6a8` |

The `FUN_00408590` vertical integration block at
`0x408dbb..0x408e1d` multiplies gravity scale by mass scale, applies the
120-tick divisor and the frame scale, then subtracts the result from vertical
velocity. The ordinary product is approximately `5 * 0.6 = 3`, while the
Moon product is approximately `5 * 0.2 = 1`, so the vertical gravity term is
one-third as large. Binary32 representation makes the ratio differ from an
exact mathematical one-third by a few parts in 10^8. The 0.2 and 0.6 values
are the exact float constants selected by the original helpers.

The Moon branch leaves base drive acceleration (`+0x868`), steering
sensitivity, health and the 5.0f gravity helper unchanged. It runs before the
400-step nominal-speed solver in `FUN_0040d440`, so that solver uses the
adjusted top speed, drag, roll and mass values.

## Native implementation and verification

`OriginalVehicleParameters::from_model_index` accepts a course theme,
defaulting to ordinary theme 0. `DriveScene::make_vehicle_parameters` passes
the loaded payload theme for the human participant, and `make_versus_cpu`
passes it for each CPU. The shared Fun loadout helper also forwards the theme.
Theme 5 applies the recovered mass, speed, drag, rolling-resistance and
final lateral-limit values before computing setup and nominal speed. Current
diagnostic selector resources (0..34 and 41..51) have no theme-5 entries, so
this wiring changes no existing Time Trial, Versus or Fun asset selection.
The Championship path routes resources 35..39 through the same payload
loading path before parameters are created.

The asset-free regression in `tests/championship/moon_test.cpp` covers all
eight models and all 1,728 combinations of engine, tire and armor levels 0
through 5. It checks each theme-5 operation, unchanged fields, ordinary-theme
defaults, non-Moon themes 1 and 9, and the adjusted nominal-speed solver.
Standalone command:

```sh
c++ -std=c++20 -O2 -ffunction-sections -fdata-sections -Iinclude \
  tests/championship/moon_test.cpp \
  src/simulation/physics/vehicle.cpp src/simulation/vehicle_attributes.cpp \
  -Wl,--gc-sections -o analysis/raw/mcr15/moon/moon_test
analysis/raw/mcr15/moon/moon_test
```

Observed local result: `mcr_championship_moon_test passed (8 models x 6^3 upgrade rows)`.
The matrix checks the constructor independently of race integration.

## Directional pads

`FUN_00408470` tests contact at VA `0x408539..0x408576` after movement.
`FUN_0040e480` (RVA `0xe480`) rounds squared drag to float at `0x40e4cc`
and the adjusted amplitude to float at `0x40e4ea`. For type 3 the base is
30 and for type 4 it is −20. The adjusted value is base × squared drag ×
18 plus half the base. Theme 5 doubles this float and divides the signed
counter by three toward zero (`0x40e4ee..0x40e508`). Each direction
component still uses the original divisor from `+0x8b8` at `0x40e524`.
The push lasts 40 ticks instead of 120. Courses 35, 38 and 39 contain
these records. The four contact cases in
`tests/simulation/original_physics_test.cpp` check both signs, timers and
vector strength through the shared motion path. The
[earned-save comparisons](#ten-race-motion-comparisons) cover positive
push timers in both visits to all three courses.

## Prepared original League H launch

The native route fixture uses 70 scripted results to produce a promotion
save (SHA-256 `da205e57cba206fb510c4fe86f5f43a9a2f3fcb3ed0cd716c44a815e3b44a1af`).
The original loaded it through the picker on Easy. Alpha had model 0,
127700 credits and cursor 35. Runs `20261213T130352Z-3849530` and
`20261213T130708Z-3852559` started DAT 35 with four laps, CPU profiles
0, 1, 2, 31, 32, 33, 34 and resources 266, 267, 281, 269, 310, 298, 312, 300.

After the [rear queue correction](MCR-15-RESTORE.md#prepared-restore-comparison),
the first pose failure persisted at tick 384 on P1 X, absolute error
6.791914185333425e-05. Tick 388 steering was −0.2804390788078308
in the original and −0.2501526474952698 natively. The original grid
had lateral limits 9 and 11.242497444152832 for P0/P1, compared with
2.25 and 2.810624361038208. Following the later unconditional store
at `0x40d6a8` resolved both failures without changing tolerances.
The shared roster projection also now reads special capacity at `+0xb09`.
The copies into `+0xb8c` at `0x40cd95..0x40cda8` and
`0x40ed54..0x40ed60` initialize remaining uses.

```sh
python3 -m analysis.qa_harness.championship_capture check easy --league 7
```

Under `mcr.championship-grid.v3` both original runs matched strictly
on 481 × 80 motion fields. Native maximum absolute difference was
1.7763568394002505e-15 on P6 X. Roster, decisions, controls, targets,
684 setup draws excluding the seed (final state 4122507663), and
483 × 232 equipment/event samples passed. This opening alone stops
before most jumps and the final decision.

## Ten-race motion comparisons

The [earned-save win](MCR-15-ENDING.md#single-player-victory-from-an-earned-save)
and [loss](MCR-15-ENDING.md#single-player-defeat-from-an-earned-save)
used separate native checkpoints and independent original repeats.
No loader substitution was active. Each trace covers two visits to
courses 35–39 with all eight cars. The
[contact projection](../qa_harness/championship_moon.py) reports
these counts per run, starting at tick 360 of each race.

| Case | Complete flights | Airborne driver ticks | Positive push timer | Positive recovery timer |
| --- | ---: | ---: | ---: | ---: |
| moon-win | 6747 | 346260 | 17445 | 68874 |
| moon-loss | 7592 | 367427 | 29631 | 91643 |

The timer columns count driver updates. One contact may span many
updates. Both runs had nonzero push timers on 35, 38 and 39 and none
on 36 or 37. Flight counts require a change from contact to flight
and a landing in the same race. Recovery and disabled cars break the
sequence. An unfinished jump can contribute airborne ticks without
a complete flight. All 88 lunar fields matched under the stated
[motion policy](MCR-15-BOUNDARIES.md), including the signed barrier
state comparison. The movement channel has its own finite residuals.

## Additional resource comparisons

The League H route fixture starts at race one. To isolate each other
course the existing QA loader replaces 35 with the requested resource
once, after the original reads that profile. Native comparisons likewise
keep the restored participants and use the selected DAT. Each pair uses
separate original processes, verifies the single logged substitution,
and restores the local profile. These are prepared grid comparisons.
They cannot show what purchases, standings or starting slots a pilot
would have earned by the corresponding race.

```sh
python3 -m analysis.qa_harness.championship_capture check easy --league 7 --lunar-course 36
```

The `mcr.championship-grid.v3` projections below compare the eight cars
for 481 ticks against the native grid and check the original repeat
strictly. The 80 motion fields use the same bounds as DAT 35. Separate
checks cover setup RNG, roster, decisions, controls, target identity and
483 × 232 equipment and event samples. Draw counts exclude the seed.

| DAT | Primary | Repeat | Draws | Final RNG | Maximum absolute motion error | Field |
| ---: | --- | --- | ---: | ---: | ---: | --- |
| 36 | `20261213T141058Z-3914524` | `20261213T141637Z-3920410` | 516 | 3079529031 | 5.551115123125783e-17 | `p1.vx` |
| 37 | `20261213T142212Z-3925089` | `20261213T142701Z-3930353` | 564 | 418254391 | 1.0842021724855044e-19 | `p5.vy` |
| 38 | `20261213T143254Z-3934661` | `20261213T143729Z-3938009` | 500 | 4084478199 | 5.551115123125783e-17 | `p1.vy` |
| 39 | `20261213T144127Z-3942189` | `20261213T144501Z-3945069` | 668 | 3765042751 | 5.551115123125783e-17 | `p5.vx` |

## Terminal contact projection

The [ending observer](../qa_harness/shim/qa_circuit_ledger.h) adds
`circuit_moon.bin` at the same post-movement call as each circuit
sample. It writes 56 bytes per car, in participant order. The normal
ledger and ordinary observer retain their previous formats. The separate
ending DLL SHA-256 is
`bbd779931d61e0ce006b4144dac3c3282dd07ab5b0ae8e2e4de7ff682d454cf0`.

The [comparison](../qa_harness/championship_moon.py) checks the contact
byte at +0x7a5, layer +0x7b8, published face +0xb60, surface +0x7c8,
recovery +0x878, pad counter +0xa54 and the two binary32 bit patterns
at +0x8bc and +0x8c0 exactly. Ground height, pitch and roll at +0x7b0,
+0x780 and +0x788 are binary64 with absolute tolerance 1e−6. The base
projection already compares all positions, velocities and yaw.

Before the full league, a private diagnostic emitted these native fields
at the post-step boundary of the existing grid probe. The 88 fields
agreed over each opening 481 ticks of the five prepared loads described
above, with maximum absolute difference zero. These opening windows
test the field mapping. They do not establish the length or outcome of
a jump later in a race.

A complete flight begins at the first airborne sample (contact zero)
after an observed supported sample from tick 360 onward. It ends on
the first nonzero contact. The reader records the preceding height,
peak height and tick, first contact and its face, surface and layer.
A disabled car or a positive recovery timer ends the measurement
without recording a landing. Unfinished spans do not count as completed
flights. The pad and recovery counts measure positive ticks, including
any overlaps. They do not count distinct activations.

## Prepared flight and object controls

The [instruction harness](../qa_harness/championship_flight.py) maps the
executable pinned above into Unicorn. The [native control](../../tests/championship/flight_test.cpp)
uses the production motion, contact, equipment, debris and object code.
Run it in the local oracle environment with the pinned EXE available.

```sh
cmake --build --preset core --target mcr_championship_flight_tests
ctest --preset core -R '^championship-flight$' --output-on-failure
python3 -m analysis.qa_harness.championship_flight build/core/mcr_championship_flight_tests
```

These are **prepared x86 comparisons**. REA and Ghidra 12.2 located the
callers and consumers (local batch
`ev_450f87cef2c068b84df76cf52f7b8413707484263ab51abcaaef285e9f73da31`).
The ranges below were checked in the instructions. Subtract `0x400000`
from a VA for its RVA. The CRT call at `0x4533ad..0x4533be` selects
53-bit precision with value `0x10000`, mask `0x30000`. The emulator
starts with control word `0x027f`. An exploratory run with the x87
default `0x037f` differed by up to 2.78e−17.

Both callers of `FUN_0044d750` read the same binary32 scale through
the DWORD theme at course +0x3f6c. Both call `FUN_0044d770` for 5.0f.
Vehicle setup stores these values at +0x8bc and +0x8c0. Debris setup
(`FUN_004102a0`, block `0x4102a9..0x4102d7`) halves the second with
`fmul` at `0x4102c5` and stores the pair at +0x1a8c and +0x1a90.
The [shared constants and selector](../../include/mcr/simulation/course_forces.hpp)
feed both native paths. Each call derives its scale from the current
theme. No saved world or global gravity toggle is required.

The same process runs theme 0, theme 5 and theme 0 again. Tick 1
is the first update after activation. Heights are simulation units
relative to a horizontal plane at zero. The table rounds for display.
Rebound is vertical velocity immediately after the first contact.

| Input | Ordinary apex (tick) | Moon apex (tick) | Ordinary / Moon landing | Ordinary / Moon rebound |
| --- | --- | --- | --- | --- |
| Jumpjet at rest | 0.125416660 (35) | 0.383541657 (105) | 70 / 211 | 0.271150034 / 0.273747263 |
| Jumpjet at forward speed 0.75, pitch 0.125 | 0.153901907 (38) | 0.469805832 (116) | 77 / 233 | 0.296548999 / 0.301743401 |
| Free fall from 0.375 | 0.375 (0) | 0.375 (0) | 60 / 104 | 0.467500079 / 0.270111136 |
| Same fall with Nitro | 0.375 (0) | 0.375 (0) | 60 / 104 | 0.467500079 / 0.270111136 |
| Debris at initial vertical speed 0.88 | 0.254479438 (70) | 0.770736933 (211) | 140 / 422 | Stop on plane crossing |

* **Cars.** The action block starts at `0x40b229` after the input latch.
  Jumpjet calls `FUN_0040d190` before the stop at `0x40b2a6`.
  Airborne attempts and two consecutive Nitro requests execute through
  the gate ending at `0x40b3b8`. Compare remaining charges, boost
  timer, contact, Z and VZ both before and after contact. Each step runs
  `0x408629..0x40868e` and `0x408dbb..0x408e23`. At Z ≤ 0 the x86
  probe supplies a level face, AL=0 and BL=1 to `0x40a385..0x40a5c1`.
  The native side selects a real flat test face. The x86 probe skips
  the face search, planar drag, effect requests and race scheduler.
* **Debris.** `FUN_00410620` updates vertical speed before displacement
  at `0x410642..0x410645`. All nine binary32 position, velocity and
  angle fields are compared to first crossing. Retirement is outside
  this routine.
* **Pads.** The full `FUN_0040e480` timer and all three impulse
  components agree for each sign, direction (0.6, −0.8, 0.25) and
  drag 0.125, 0.11 and 0.035. This isolates the response from the
  original collision search.
* **Other objects.** In `FUN_00411b40` the non-homing ID 4 shot travels
  along (0.8, 0, 0.6) at 6 units per second. The XYZ stores at
  `0x411d9a..0x411dc4` show no lunar acceleration. The manager handles
  ground tests separately from `0x411879`. With no participants
  `FUN_0040f900` reaches `0x40fa48..0x40fa66` directly. Two linked
  records of kind 0 and 4 retain their initial heights 0.375 and
  0.385 as their +0x10 lifetimes decrease. The native comparison
  starts after deployment. All three objects run for 96 ticks per
  theme, before expiry. Static inspection separately shows
  `FUN_004101c0` passing ID 9 at `0x41023b` to `FUN_00411390` at
  `0x41025c`. Homing, impacts, expiry and secondary effects are
  outside this comparison.

The initial result for `mcr.championship-flight.v1` with the local optimized test
binary `8bef319b700fd517e7c6c64a1cc9e41cba4792979fc9e0d3bd73a2b72af27a0c`
was PASS over 19,622 fields. All 1,186 vehicle updates matched with
maximum absolute error zero against a 1e−12 bound on the four binary64
values. The 702 debris steps, 18 pad vectors and 288 object steps use
exact integer and binary32 comparisons. The second ordinary pass
reproduced the first. The natural race evidence uses a separate
post-movement projection and its own error budget.


## Additional motion controls

The [boundary investigation](MCR-15-BOUNDARIES.md) adds 81 terrain
queries and two stores on each of 256 volcanic launches to the
previous 19,622 checks. The independent executable blocks and the
native fixture with SHA-256
`67ebb5e44f8334422df9dd00bdbd1718e42274fbe94b60d38c7a4aa614f5c653`
agreed on all 20,215 checks. That run included zero maximum error on
the four trajectory measurements. These are prepared controls. The
course-38 diagnostic separately follows the original cars through a
barrier contact, destruction and reactivation.
