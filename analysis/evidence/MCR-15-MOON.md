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
Natural promotion into League H is still unverified.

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
vector strength through the shared motion path. A positive lunar pad
contact remains unverified against a live original trace.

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
483 × 232 equipment/event samples passed. Later motion, recovery
and the natural original ending remain open.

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
