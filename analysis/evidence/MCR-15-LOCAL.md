---
title: "MCR-15 local Championship participants, input and viewports"
summary: "Pinned x86 findings for the mode-5 local Championship path, per-player input and camera ownership, race ordering, and its ten-race course schedule."
category: evidence
status: current
tags:
  - mcr-15
  - championship
  - local-multiplayer
  - evidence
---

# MCR-15 local Championship participants, input and viewports

## Provenance and scope

- Canonical `AsphaltDuell.exe` SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
  Canonical DAT SHA-256
  `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Addresses below are virtual addresses in the PE image at `0x400000`.
- Static disassembly used GNU `objdump` 2.47 with Intel syntax.
- The [two-driver opening](#two-driver-opening) below extends the pinned
  instructions and prior isolated captures documented in
  [local players](FRONTEND-LOCAL-PLAYERS.md), [multiplayer routes](FRONTEND-MULTIPLAYER-ROUTES.md),
  and [split viewport comparisons](MCR-13-FULLFRAME-VIEWPORT.md).

This note maps the local Championship path far enough to inform the native
runtime. The exact menu callback into race startup, independent inputs
for three or four original players and a mode-5-specific viewport
comparison remain outstanding.

See the [native runs](MCR-15-SMOKE.md) for separate input tests on all four roster sizes.

## Existing original observations

The local-player captures establish that the entry screen accepts distinct
drivers in player positions 1 through 4, closes gaps in the selected list,
rejects duplicate drivers, and opens a separate car selector and game menu for
each selected driver. The recorded Championship path shows two local players,
11,500 credits each, and the fields `Credits`, `Points`, `Needed` and `League A`.
Starting from the last player's menu reaches an original race displayed in
split screen. These are menu and entry observations. The old race capture does
not identify which driver owns each viewport or record driving inputs.

The relevant run is `20261128T205549Z-2792044`, as indexed in
`FRONTEND-LOCAL-PLAYERS.md`. The capture files are no longer present in the
workspace. The one-through-four local-player selection and compaction are
documented from runs `20261128T204356Z-2770748` through
`20261128T210148Z-2802693`.

For comparison, the original two-participant Deathmatch capture
`mcr13-r161-emp-impact-same-model` has P0's HUD and camera in rows 20–239 and
P1's view in rows 240–459 of the post-HUD frame. This directly establishes the
top/bottom assignment for that prepared Fun session. Mode 5 shares the
participant camera and race-frame path at the static call sites below, but the
same top/bottom assignment has not been measured in a local Championship
frame.

## Mode-5 race setup and the eight-row roster

### Selector and participants

`FUN_00418da0` (`0x18da0`) copies a selector from its setup buffer at `0x418e40`.
If setup byte `+0x18` is nonzero, it forces selector value 5 at `0x418f56`.
The direct selector-to-menu-event edge that supplies this flag on the observed
local Championship route has not been captured. Existing frontend evidence
associates the local Championship route with selector 5. Treat the selector
association as an inference supported by the menu route and static dispatcher,
not as a captured register value.

In the setup state, `+0x304c` is copied from setup-buffer `+0x1c`, and
`+0x3050` is set to `8 - +0x304c` (`0x418e2f–0x418e3a`). The row builder later
walks eight records. For a row without a supplied local record, it generates a
computer record when the selector is 1, 5 or 6. Selectors 3 and 7–9 bypass this
fill path (`0x4197e5–0x4198c7`). The mode-5 path uses the non-Versus branch,
which advances the computer-name cursor instead of drawing a random profile
candidate (`0x419856–0x4198c7`). The corresponding Versus selector 6 has its
separate random-candidate path at `0x41986a–0x4198a7`.

The established selector-5 static path therefore points to a roster of eight
race rows with the configured local rows followed by computer rows filling the
remaining count. One through four humans imply four through seven generated
computers respectively. The two-human case has runtime evidence below.
The other counts are static inferences. The shared constructor then reads
each row's controller profile and difficulty and initializes a CPU controller
for rows with a nonnegative profile at `0x421fd4–0x422008`. Existing
MCR-14 CPU evidence describes that shared controller setup. It does not
establish Championship-specific decisions or their parity.

For a new session, `FUN_00419000` initializes the eight start-slot descriptors
to `[0,1,2,3,4,5,6,7]` and clears league/race counters (`0x419326–0x419345`).
`FUN_0041ac40` copies the descriptors into the setup passed to
`FUN_00421f10`; that initializer copies its sidecar into a local eight-entry
array, then `FUN_0041fce0` indexes course start coordinates and yaw by the
corresponding row (`0x421f8e`, `0x422016–0x422028`, `0x422244`). Effective
mode-5 start slots after UI callbacks and the loaded-save slot order have not
been read at runtime. See [start-grid evidence](MCR-10-START-GRID-DATA.md)
for the boundaries of the existing selector-3 observations.

### Map from local participants to race rows

The standard initializer `FUN_00421f10` is reached by selector values 1, 5 and
6 through the common branch at `0x41aef3–0x41af0a`. It stores the descriptor
row count in coordinator `+0x40ffc`, difficulty in `+0x16e0`, and sets
`+0x16d8` to zero (`0x421f23–0x421f6c`). While walking rows in ascending order,
it adds a row index to the inline map at `+0x2b0bc` when that row has an active
participant marker (`descriptor + 8 != -1`, `0x421fae–0x421fc7`). The map
entry is a driver-row index. CPU flags live separately in
`+0x2af9c + 4*row`, with bit 2 set when CPU-controller setup succeeds
(`0x421ffc–0x422008`).

The resulting maps are the interface between local participant order and
internal race rows. Input and camera code dereference the map. The configured
player selection order and the map both walk in list order, but no local
Championship trace has yet compared the actual map with the selected profile
names. Preserve the map in a native championship roster instead of assuming a
participant ordinal is itself a driver-row ID.

## Input and per-tick order

`FUN_0041efe0` calls `FUN_004201b0` once in the main race loop, then reaches the
input sampler `FUN_00447f50` when the shared tick is divisible by six
(`0x41f101`, `0x41f168–0x41f17d`). The sampler bundle contains a participant
count, participant-to-driver map and driver flags. It processes local
participant entries in ascending participant ordinal. For each entry it maps
to a driver row, tests flag bit 2, skips CPU-controlled rows, and calls
`FUN_0040d2b0` for human-controlled rows (`0x44806c–0x4480c8`). Thus the
separate local drivers' input is sampled through a shared race session and
the per-participant map, with six-tick sampling cadence. The Easy
two-player trace checks both command writes through tick 480.

Within `FUN_004201b0`, the original increments one shared tick, visits CPU
controller rows in ascending race-row order, then runs vehicle motion for all
race rows in ascending order (`0x4201bc–0x42026b`, `0x420269–0x420293`). The
local Championship should therefore advance one shared roster and one shared
course each tick. Building each human as an independent race session would
lose the observed ordering and shared collision state.

The pinned input defaults initialize the first keyboard slot with arrow keys
and five action keys. The other three player slots begin unbound in
`FUN_00429c10` and `0x42a000`. The frontend offers a Controls screen for each
driver, but the original local Championship has not been tested with
independent keyboards or controllers. Do not treat successful split-screen
rendering as proof that each local player has a usable independent binding.

## Split viewport ownership

`FUN_004215c0` runs after the per-tick update from `FUN_0041efe0` at
`0x41f234–0x41f24f`. It obtains the renderer owner through the global pointer
at `0x46f164`, iterates participant ordinals, looks up each ordinal's driver
row in `coordinator + 0x2b0bc`, calculates a separate projected origin from
that row's state, and calls `FUN_00441740` with the participant ordinal
(`0x4215c9–0x421638`, `0x421646–0x4216ce`).

`FUN_00441740` indexes prior X/Y raster origins, deltas and viewport bounds by
the passed participant ordinal (`0x441750–0x4417e4`). Its surface operation is
performed through the same renderer owner. The original owns one coordinated
race and renderer path with a camera/raster state per participant ordinal.
The camera subject is the driver row selected by the map. This supports
separate participant views within one game surface.

The two-player prepared Fun capture establishes the 220-row upper and lower
view regions, with P0 above P1. The original local Championship entry capture
is only labeled split screen. It does not record the selector at
`0x41aec8`, active participant count, mapped camera subjects, viewport
dimensions, or a frame tied to the camera reads. Therefore the two-player
Championship camera still needs a runtime matchup. The [viewport setup
jump table](MCR-15-VIEWS.md#original-rectangles) establishes static bounds
for all four roster sizes.

## Ten-race league schedule

In the standard coordinator branch, `FUN_0041ac40` passes league
`+0x3054` and race counter `+0x3058` to `FUN_0044ed60` (`0x41adcb–0x41ade2`).
Selectors 1, 5 and 6 share the call into `FUN_00421f10` at `0x41af0a`. The
course function indexes the 80-row table at `0x46cbb8` by
`10 * league + race`. The race dispatcher uses the first DWORD, then passes
the result as course resource to the loader. This is the race resource path,
not merely the preview's second or third table word. See the static table
walk-through and assertions in [MCR-15 setup evidence](MCR-15-SETUP.md#league-preview-table-and-schedule-boundary).

The first-DWORD values repeat every five races. The static route gives
`resource = 5 * league + (race % 5)` for league indices 0–7 and race indices
0–9. This maps forty table positions to course resources 0–39. The first
seven leagues cover resources 0–34. League 7 covers 35–39, the five Moon
resources. The same dispatcher uses this table for mode 5. The full runtime
sequence through a promotion boundary has not been captured in mode 5.

## Findings and remaining checks

| Topic | Established | Still open |
| --- | --- | --- |
| Local route | One original two-player Championship reached a split-screen race. The menu supports one to four local profiles. | Exact menu callback and coordinator value at race entry. |
| Opponents | Selector-5 static path fills absent rows to the eight-row race roster. | Other counts, names and local difficulty effects beyond the Easy pair. |
| Input | Mapped human rows receive controls every six ticks; CPU rows use a separate controller pass. | Three or four human commands in the original and remapping after elimination. |
| Viewports | Camera state is computed per participant ordinal from its mapped driver row. | Mode-5 camera identity, HUD and three/four-player runtime frames. |
| Order | One shared coordinator performs CPU passes and then physics passes in row order. | Events and contact order beyond the opening command and pose projection. |
| Schedule | The common selector 1/5/6 race path resolves `league*10 + race` through the 80-row table, whose first word repeats five course resources every five races. | Natural course sequence, course changes after results, and Moon race/ending path. |

## Reproduction

Verify the pinned executable and inspect the setup, input, camera and schedule
instructions from the repository root.

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x418da0 --stop-address=0x419000 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x4197e5 --stop-address=0x4198d9 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x41ac40 --stop-address=0x41af25 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x421f10 --stop-address=0x422058 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x447f50 --stop-address=0x4480da original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x4215c0 --stop-address=0x4216d3 original/asphalt-duell/AsphaltDuell.exe
objdump -d -M intel --start-address=0x441740 --stop-address=0x4418b9 original/asphalt-duell/AsphaltDuell.exe
```

The 80 table records can be checked from file offset `0x6cbb8` with the script
in [MCR-15 setup evidence](MCR-15-SETUP.md#league-preview-table-and-schedule-boundary).

## Two-driver opening

Run `20261213T144940Z-3948092` used ordinary local Championship menus,
Easy, seed 10000 and two isolated keyboard layouts. The profile selects
Alpha and Bravo. At 182 and 203 seconds the respective garage screens
show 1700 credits, zero points, Needed 1400 and League A after each
model-0 purchase. Both drivers accepted Start. There were no prepared
placements, rewards or driving states.

The harness rejected the first attempt at reading the trace because it
expected only 481 telemetry records. Batch mode uses MAX_SIM_TICKS 490.
FUN_ORACLE_END 480 limits the motion channel, leaving nine additional
telemetry records. The corrected checker requires all 490 telemetry
records and 481 motion samples. No trace bytes were edited.

In the command records the count at coordinator `+0x40ffc` is 8.
The participant count is 2. Slots 0 and 1 have role 1 and the following
six have role 2 at `+0x2af9c + 4*row`. Human input polls reach the
latch from VA `0x4480c8`. Every six ticks beginning at zero the two
polls precede the CPU pass. Both drivers accelerate at 360. At tick
390 the first still steers left and the second releases left. The
checker validates each driver's arguments, post-latch fields, CPU
controller bindings and Easy profile IDs 0 through 5. It uses the
same command decoder as the Versus and Single Player comparisons.

```sh
python3 -m analysis.qa_harness.championship_local check
```

The native replay enters the first two-player garage sequence via
`--local-season 2 --sample-direction 480`. Both vehicles use the
ordinary stock buy and Start actions. Native key states must match the
frozen streams independently. The first motion bit difference was P0
VX at tick 360. The largest absolute difference was P2 VX at
1.9722312248736985e-21. All 481 × 80 motion fields passed. This
does not compare camera pixels or local settlement.

The independent repeat `20261213T145529Z-3952475` passed exact motion
comparison under `mcr.championship-local.v1`. Both runs passed the
per-seat command checks, resource and lap checks, and profile restoration.
These observations cover the contiguous initial human slots only.
