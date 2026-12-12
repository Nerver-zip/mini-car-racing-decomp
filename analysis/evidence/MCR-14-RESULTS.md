---
title: "MCR-14 Versus finish order and race exit"
summary: "Pinned Versus finish ordering, results-screen limits, native presentation paths and open comparison points."
category: evidence
status: current
tags:
  - versus
  - results
  - controller
  - lifecycle
---

# MCR-14 Versus finish order and race exit

- Investigation date: 2026-12-12
- Exact game edition: canonical hash-pinned Asphalt Duell build
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Static tool: GNU objdump (GNU Binutils) 2.47, x86 Intel syntax
- Classification: statically observed instructions; native helper tested in isolation; see the later natural Versus results capture below

## Question

How does the original Versus race assign places, decide that the race may end,
and handle computer controllers after a driver has finished?

## Observations

### Versus session and participant flags

The standard descriptor initializer `FUN_00421f10` sets coordinator mode
`+0x16d8 = 0` at VA `0x421f23..0x421f29`. The Fun initializer sets this field
to 2 and the Time Trial initializer sets it to 1. Thus the mode-zero branch of
the result helper is the static Versus candidate.

For each descriptor, `FUN_00421f10` calls `FUN_00403490` when the participant
profile at descriptor `+0x0c` is nonnegative. When that initialization
succeeds, it sets bit 2 in the per-driver word at coordinator
`+0x2af9c + 4*i` (`0x421ffc..0x422008`). The profile-negative branch instead
increments coordinator `+0x41004` (`0x422010`). In the later result routine,
that same per-driver bit is tested before incrementing `+0x41008`. Together,
these instructions identify `+0x41004` and `+0x41008` as the expected and
completed counts of rows without a successfully initialized CPU controller.
For the captured Versus setup, these are the human rows.

### Lap finish classification and place assignment

`FUN_00421320` (RVA `0x21320`) is called from `FUN_0041efe0` at VA
`0x41f378`, after the per-update coordinator and race work. In mode 0 it walks
the car rows from index 0 upward (`0x42134f..0x42135b`, stride `0xbb8`). It
skips a row while its completed-lap field `+0xac4` is less than required laps
`+0xac8` and its finish-lock byte `+0xad3` is clear (`0x42135b..0x42136e`).
It also skips a row whose rank entry at coordinator `+0x41038 + 4*i` is already
nonnegative (`0x42136e..0x421370`).

For a newly classified row, the helper scans the rank-availability bytes at
`+0x4100c` from the beginning and selects the first nonzero byte
(`0x4213d2..0x4213e0`). The race-loop initializer sets the eight availability
bytes to one at `0x41f092..0x41f09d`; assigning a place writes the selected
zero-based index to `+0x41038 + 4*i` and clears that availability byte
(`0x4213e0..0x4213e9`). The loop scans drivers in roster order, so drivers
that become eligible in one coordinator update are assigned places in
increasing roster index. The routine does not sort by lap duration or route
progress.

Every newly classified driver increments `+0x41058`. If its coordinator
participant flag at `+0x2af9c + 4*i` lacks bit 2, it also increments
`+0x41008` (`0x4213e9..0x421400`). A finished CPU receives a place and
increments the total classification count, but does not count toward the
human completion gate.

### Versus race-end condition and runout

The race loop initializes `+0x41014` to 240 when mode is 1 and to 600 for
other modes (`FUN_0041efe0`, `0x41f053..0x41f072`). In the ordinary results
branch, `FUN_00421320` returns false while `+0x41008 < +0x41004` and returns
true only after the count reaches the target and the runout expires
(`0x42150f..0x421547`). On each qualifying call it decrements `+0x41014`;
mode-zero Versus therefore runs for 600 qualifying coordinator updates after
the last human row is classified. The caller exits when this helper returns
true (`0x41f378..0x41f383`).

The counter starts at 600 at race initialization but is decremented only once
the human counts match. The update that classifies the last human also passes
through the count check and decrements it. This yields 600 qualifying calls
including that update.

### Controller calls after an individual finish

`FUN_004201b0` increments the coordinator tick and traverses the participant
rows before motion. At `0x420238..0x420250`, it checks the controller bit 2
and calls `FUN_00403870` for each CPU row. That loop contains no completed-lap
or finish-lock gate. The routine is reached on every coordinator update;
the call receives a refresh flag that selects the new-decision path at the
captured cadence, while held updates reapply the cached command, as recorded
in [MCR-14 tactics](MCR-14-TACTICS.md#call-context). Vehicle motion follows
the controller pass at `0x42027d` and applies the finish-lock control behavior
in `FUN_00408470` (`0x4084e1..0x408521`). Static control flow therefore
supports continuing the controller update/latch path until the overall race
loop exits, including after an individual CPU has been classified. It does
not establish that the controller's internal state or decision values remain
identical after its car finishes.

### Exceptional rank path and unfinished rows

The outer loop also calls `FUN_004233f0` at VA `0x41f184` and `0x41f633`.
For a row whose per-driver event byte at coordinator `+0x414c8 + i` is set
and whose place remains negative, it searches the availability bytes from
the last place toward the first, assigns the highest remaining place, clears
that event byte, and sets the car's `+0xad3` finish-lock byte
(`0x42341b..0x423462`). It updates the same classification and human-finish
counts, with the same CPU-bit exclusion.

The writer and semantic trigger for `+0x414c8 + i` were not identified in
this investigation. This path can affect exceptional or unfinished rows, so
the evidence does not establish their final result order. The native helper
leaves unclassified drivers without a place and does not reproduce this
opaque event path.

## Native implementation

`VersusResults` in `include/mcr/simulation/versus_results.hpp` consumes the
fixed CPU/human roster and each tick's `{laps_started, laps_required,
finish_lock}` values after route updates. It exposes zero-based finish place,
classified standings, a latched race-end flag, and the remaining Versus
runout. It implements the observed lap/finish-lock path only. It does not
implement the unresolved `+0x414c8` exceptional path, Fun-mode result logic,
or result-screen composition.

The `RaceDrivers` integration calls `VersusResults::update` after all
participants' `TimeTrialSession::post_step` calls. The race host should stop
calling `step` after `results().race_finished()` becomes true. The controller
dispatch remains active through the runout, preserving the original outer
loop order.

## Reproduction and tests

Verify the executable and inspect the relevant call sites without running the
game:

```sh
sha256sum /mnt/asphalt/AsphaltDuell.exe
objdump -d -M intel --start-address=0x421f10 --stop-address=0x422020 /mnt/asphalt/AsphaltDuell.exe
objdump -d -M intel --start-address=0x421320 --stop-address=0x421548 /mnt/asphalt/AsphaltDuell.exe
objdump -d -M intel --start-address=0x4233f0 --stop-address=0x423480 /mnt/asphalt/AsphaltDuell.exe
objdump -d -M intel --start-address=0x41f0f0 --stop-address=0x41f390 /mnt/asphalt/AsphaltDuell.exe
objdump -d -M intel --start-address=0x4201b0 --stop-address=0x4202a0 /mnt/asphalt/AsphaltDuell.exe
```

Asset-free standalone regression:

```sh
c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude \
  src/simulation/versus_results.cpp tests/versus_results_test.cpp \
  -o /tmp/mcr14-versus-results-test
/tmp/mcr14-versus-results-test
```

The test covers roster validation, no invented placement for unfinished
drivers, CPU finish placement without advancing the human exit gate,
same-update roster-order ties, the finish-lock condition, standings order,
and exactly 600 post-human-finish updates. This is a native helper regression,
not original/native behavioral parity evidence.

## Local DAT-backed route and roster QA

Early experiments below precede the [final native sweep](MCR-14-CPU.md#native-coverage).

`analysis/qa_harness/versus_tracks.cpp` is a standalone, asset-backed QA
runner for the production `RaceDrivers`, course collision world, and opponent
navigation. It reads the local DAT and covers legal frontend Versus course
resources 0 through 34. It keeps participant 0 human-controlled. For P0 input
generation only, a separate `CpuDriver` shadow follows P0's observation and
turns its analog command into digital keys: accelerate at throttle above 0.05,
brake below -0.05, left below steering -0.25, and right above steering 0.25.
The shadow decision refresh is every fourth simulation tick; the generated
human key state is sampled and held every sixth tick. Pre-green input is
suppressed. Spans are half-open intervals, `start end mask`, with bits 1 up,
2 down, 4 left, and 8 right. This is a reproducible input-script generator,
not evidence that the original CPU uses these analog-to-key thresholds.

For course 0, one lap, one Easy CPU, model 0/paint 0 P0 and model 0/paint 1
P1, with P1's Easy profile-24 controller and level-1 front weapon ID 2, the
runner generated 107 spans. P0 finished first at tick 3481, P1 also finished,
and the race exited at tick 3481. The shim-format script is archived locally
at `analysis/raw/mcr14/versus-course0-easy-1cpu-input-shim.txt` and native
format at `analysis/raw/mcr14/versus-course0-easy-1cpu-input.txt`.

The all-course maximum-roster sweeps used one assisted human plus seven CPUs,
all model 0 with paint variants matching their roster indices, and the same
ID 2 level-1 front weapon on each CPU. Each difficulty passed on all 35
courses: P0 and all seven CPUs received a finish place, and race-end fired.
The observed native results were:

| Difficulty | Courses passing | P0 place range | Race exit tick range |
| --- | ---: | ---: | ---: |
| Easy | 35/35 | 1st–8th | 3500–9633 |
| Medium | 35/35 | 1st–8th | 3488–9527 |
| Hard | 35/35 | 2nd–8th | 3385–9251 |

The per-course summaries are archived locally as
`analysis/raw/mcr14/versus-{easy,medium,hard}-7cpu.stdout.txt`; the adjacent
`.stderr.txt` files are empty on successful runs. `input-hashes.sha256`
pins the local canonical DAT and the standalone runner binary used for these
sweeps.

The exact local commands to rebuild and regenerate the P0 script are:

```sh
c++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Iinclude \
  analysis/qa_harness/versus_tracks.cpp \
  build/core/libmcr_vehicle_simulation.a build/core/libmcr_core.a \
  -o /tmp/mcr-versus-tracks
/tmp/mcr-versus-tracks /mnt/asphalt/datfile.dat --course 0 --computers 1 \
  --difficulty easy --max-ticks 10000 --emit-input --format native \
  >analysis/raw/mcr14/versus-course0-easy-1cpu-input.txt \
  2>analysis/raw/mcr14/versus-course0-easy-1cpu-summary.txt
/tmp/mcr-versus-tracks /mnt/asphalt/datfile.dat --course 0 --computers 1 \
  --difficulty easy --max-ticks 10000 --emit-input --format shim \
  >analysis/raw/mcr14/versus-course0-easy-1cpu-input-shim.txt \
  2>analysis/raw/mcr14/versus-course0-easy-1cpu-summary-shim.txt
```

Roster sweep commands:

```sh
/tmp/mcr-versus-tracks /mnt/asphalt/datfile.dat --all-tracks --computers 7 \
  --difficulty easy --max-ticks 10000 \
  >analysis/raw/mcr14/versus-easy-7cpu.stdout.txt \
  2>analysis/raw/mcr14/versus-easy-7cpu.stderr.txt
/tmp/mcr-versus-tracks /mnt/asphalt/datfile.dat --all-tracks --computers 7 \
  --difficulty medium --max-ticks 12000 \
  >analysis/raw/mcr14/versus-medium-7cpu.stdout.txt \
  2>analysis/raw/mcr14/versus-medium-7cpu.stderr.txt
/tmp/mcr-versus-tracks /mnt/asphalt/datfile.dat --all-tracks --computers 7 \
  --difficulty hard --max-ticks 12000 \
  >analysis/raw/mcr14/versus-hard-7cpu.stdout.txt \
  2>analysis/raw/mcr14/versus-hard-7cpu.stderr.txt
```

These route tests use the checked-in native engine with the local canonical
DAT, but they do not compare Original telemetry, confirm menu roster setup,
or validate the original result screen. The helper does not exercise the
unresolved `+0x414c8` exceptional rank path. A sweep pass establishes only
that this configured native roster completes these course resources under
the selected input aid and tick cap.

## Live position and results order

In the pinned image, VA `0x41fe91` passes the coordinator rank array
`+0x41018` to HUD setup at `0x41fedc`. The loop at `0x41ff0f..0x41ffcc`
initializes it to driver order. After each route update, `0x42068a..0x4206d7`
computes a 32-bit key from the remaining lap count times 1,000,000 plus
route remaining (`car+0xacc`), indexed by **previous** rank. The signed
comparison at `0x420a16` swaps the current entry with every later smaller
entry. Equal entries do not swap directly, but a third driver can reverse
them. The inverse permutation is published at `0x420a88` and the HUD
reads it at `0x43c5a0`. This is distinct from the fixed finish place.

The later pass `FUN_004231b0` (RVA `0x231b0`) collects unclassified rows
in live order, writes known places first, then fills vacant positions.
The false-argument path partitions remaining computers ahead of humans
(`0x4232a0..0x423324`). On a normal single-human finish only CPUs can
remain unclassified, so either path gives the same order.
`VersusResults::result_rows` includes them without inventing a finish
time. The earlier limitation on exceptional classification still applies.
The native tests exercise the three-way swap, previous-rank tie, lap
weight, and inclusion of unfinished cars. Live rank and incomplete
results are instruction-derived pending comparison against HUD samples.

## Presentation: live ordinal, Time Trial fields, and minimap markers

### Original observations

The pinned original Versus frame in run
`20261212T140249Z-3009969`
(`analysis/raw/runtime-traces/mcr03/followup/20261212T140249Z-3009969/screen.png`,
SHA-256
`6d832958721ea4e929fda127b8d2d17a294a8fbf395211d9a96d3228807dc341`)
shows player 0 in `2ND` at the upper left, with the first visible ink near
logical `(135, 0)`. The sampled solid yellow is RGB `(255,255,99)`, equivalent
to RGB565 `0xffec`. The same frame shows lap, minimap and health, with no `BT:`
label or best/running timers at the top right.

### Static resource mapping

On executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0043ab10` loads large digits DAT 198–207 at `hud+0x22c` and ordinal
suffix pointers at `hud+0x27c`: DAT 219, 220, 221 and 222, with the DAT 222
pointer repeated for the remaining roster positions (`0x43ad50..0x43af22`).
Local DAT decoding identifies the suffixes as `1ST` (23x20), `ND` (24x18),
`RD` (23x18) and `TH` (21x18). `FUN_0043c390` (`0x43c5a0..0x43c625`)
uses the same zero-based ordinal index to select the suffix, the large digit
starting at DAT 199, and the RGB565 color at `hud+0x21a + 2*place`. The
captured first-place color is `0x67ec`; the second-place screenshot color is
`0xffec`. The owning routine is `FUN_0043bc50`, including the block at
`0x43be10`. Its fourth argument is the total car count from coordinator
`+0x40ffc` (`0x41feba..0x41fedc`, `0x43bc5e..0x43bc83`), saved at HUD
`+0x20`. The jump table at `0x43c27c` is indexed by count minus one.
With 1–3 cars the second place is yellow, third red. With 4–5, second
and third are yellow. With 6–8, second is green and third and fourth
are yellow. All remaining valid places are red. See the RGB inputs and
ordinal stores at `0x43bf43..0x43c0b4`.

### Native implementation and checks

The full race HUD now loads DAT 219–222 once, draws the player ordinal from
`RaceDrivers::rank(0)`, and draws minimap markers from every active Versus
driver state. Versus retains the lap label/digit, minimap, status strip and
health bar while hiding the Time Trial `BT:` label and both timing rows. The
ordinal helper supports the eight legal places, right-aligns the digit at
x=160, and places the suffix at `(160,9)`.

`tests/time_trial_hud_test.cpp` covers the 2nd- and 8th-place sprite selection,
color, placement and invalid-place guard, plus the Versus HUD timing-field
suppression while retaining lap and ordinal content. The R31 eight-car frame at native tick 410 showed the same fourth-place
ordinal as the Original terminal frame 409 in `20261212T142852Z-3033857`,
but its color was red. The count-indexed palette above addresses this
difference. These frames are visually registered by race phase, without
a frame-exact identity claim.

## Opponent cars, equipment, destruction and smoke presentation

### Static resource evidence

On the pinned executable and DAT identified above, `FUN_0040f060` builds
definition 5 at stack row `0x124` as interaction kind 20, with contact key 418
(`0x40f1ac..0x40f1f7`; row layout and pickup meaning are recorded in
[MCR-13 round 14](MCR-13-OPEN-ITEMS-ROUND14.md#21-row-layout-and-definitions-static)).
The same initializer's effect lookup list places effect 60 (`0x3c`) in the
sixth item slot (`0x40f477`); its row copy loop advances by `0x20` from
definition 0 (`0x40f4f4..0x40f5d5`). Scanning the locally extracted canonical
DAT resource 357 (SHA-256
`f13921ed754ef63c8d70a653c22ddca132750e3857b259a31349f0dd4168e929`)
identifies the effect-60 type-1 BM15 bank at relative offset 103390: 30 frames,
with frame 0 sized 14x18 and anchored at (-7,-17). The first frame is a small
gold dollar sign. The 26-bank effect scan is documented in
[MCR-13 laser presentation](MCR-13-LASER-PRESENTATION.md).

### Native presentation path

The Versus viewer prepares one model/paint scene for each distinct CPU vehicle,
then projects each active CPU car through the shared mode-1 vehicle renderer
with its model-specific shadow. The renderer uses screen-height ordering around
the human car. This extends the opponent scene work from the car presentation
pass; no matched Original/native opponent frame was captured here, so projection,
body overlap and shadow parity remain unverified.

`on_versus` snapshots the human inventory for the existing DAT 229-232 equipment
HUD. Front, rear and extra ammo use the same drawing helpers as Fun. CPU
destruction sprites use the car `respawn_timer` and the existing 25-frame
`destruction_fireball_frame_index`; their projected position follows the same
camera-center adjustment used by the prepared target path. Native fireball
placement relative to opponents, visibility spans and complete scene ordering
were not compared with an Original Versus destruction.

Definition 5 now draws effect 60 frame 0 from the decoded BM15 bank. Its original
30-frame cadence and initial frame are not recovered, so the native pickup stays
on frame 0. The asset-gated `asphalt_duell_bm15_test` checks the bank frame count
and first-frame dimensions and anchor; that test was added but not executed in
this shared-work pass.

The drive loop passes its shared `OriginalSmokePool` to the viewer. Its existing
smoke compositor consumes all emitter slots, including the four wheel emitters
reserved for each Versus participant. All reserved wheel ribbons currently draw
before every car body; their per-opponent depth order and full-frame comparison
remain open. Projectiles and weapon sprites continue through the shared manager
and existing renderer queues.

A one-human roster is accepted by the viewer. Opponent scene preparation and
rendering safely produce an empty list, and the existing minimap pass retains
the human marker. This is source-path coverage; a frontend race with zero CPUs
was not captured visually.

## Versus results-screen presentation and return path

### Static ordering helper

The pinned EXE SHA-256 remains
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`. In
`FUN_004231b0` (RVA `0x231b0`), the routine sets the order-cache byte
`+0x41488`, initializes `+0x4148c` to `-1` for each active driver row, and
builds an ordered array of driver-row indices. It reads the per-driver live
rank ordinal at `+0x41018`, each driver's assigned finish place at `+0x41038`,
and controller flag mask `0x2` at `+0x2af9c + 4*i`. Rows with a known place are
written to `+0x4148c[place]`; rows without a place are accumulated in live-rank
order. A nonzero argument fills remaining places in that order. A zero argument
puts the remaining CPU rows before the remaining non-CPU rows, preserving the
collected order within each group (`0x4231d0..0x423331`).

`FUN_0041b1c0` calls the helper with argument 1 when `+0x41488` is clear
(`0x41b3af..0x41b3c6`), then copies the output order to `+0x335c` and remaps
`+0x337c` (`0x41b3ca..0x41b479`). Pause-dialog result `0x430` reaches the
argument-0 call at `0x41fb3f`; the handler then writes event result 2 and
returns false (`0x41fb44..0x41fb53`). The result `0x430` being Cancel race is
inferred from the dialog context and the captured Pause labels.

A separate selector display consumer, `FUN_00444d30`, reads the later
`+0x335c` map and indexes participant helper records to draw names, as traced in
the [MCR-10 participant-map follow-up](MCR-10-START-GRID-QA.md#participant-map-rebuild-and-selector-display-read-only-ghidra-follow-up-2026-11-14).
That path supports using participant identities to recover selector labels; it
does not establish the name source used by the Versus results screen.

This routine returns participant identity order only. It does not read a name,
emblem/resource ID, elapsed time, or display caption. The mode-0 finish branch
of `FUN_00421320` (`0x42134f..0x421400`) checks lap completion and finish lock,
allocates a place from the availability bytes, and updates the finished counts;
the elapsed-time comparison is confined to the separate mode-1 branch at
`0x42137f..0x4213c6`. The reviewed Versus finish-order path therefore does not
establish per-car finish times or support treating native `finish_ticks` as an
original display field.

### Initial screen evidence and provisional native composition

This section records the pre-R42 hypothesis. The [subsequent UI run](#natural-versus-results)
supersedes the time column and direct return. Both have been removed.

The observed `0x7C` Race results screens available in this repository are from
Championship and Fun paths, not Versus. The Championship capture shows its
statistic columns; captured Fun screens show different mode-specific tables.
Emblems DAT 125–137 are observed on the subsequent `0x87` Overall Rating
screen, where they are drawn at 16x16. These observations do not establish that
the Versus result table includes an emblem, a time column, or the same row
labels. The captured Fun and Championship `Ok` transitions also do not prove
the Versus destination.

Before R42 the `versus_result` branch of
`compose_race_results` drew `Rank`, `Player`, and `Time`, formats
`finish_ticks` with `format_original_race_time`, and draws no icon. The caller
named the human from the selected profile and labels opponents
`CPU N`. Those labels, the `CPU N` names, the time column/format, and the lack
of an icon are native assumptions pending a captured original Versus result.
The result-row ordering can use the original map semantics above: map each
`+0x4148c` driver row to its participant name, and use the row position for the
display rank. Do not copy the `0x87` rating emblems into the `0x7C` Versus table
unless the Versus capture shows them. If the capture confirms a time field,
trace its original source and formatter separately before wiring native
`finish_ticks` into that column.

The static outer path returns from the race-mode routine `FUN_00421f10` to
`FUN_0041ac40`, which performs its post-call mode handling and cleanup before
returning to the front-end coordinator `FUN_00419580` (`0x419a66`). The
reviewed bodies do not expose a direct `0x7C` renderer call or a Versus
results-`Ok` destination. Thus the native action that sends Versus `Ok` to the
course selector remains unverified against the original. The Original Versus
result screenshot and its click-through capture were still needed at this stage.

## Maximum-roster CPU decision comparison

### Offline decision replay

The admitted Original run is
`20261212T142852Z-3033857`, captured from the canonical executable
(`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`) and
DAT (`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`).
Its manifest is `observed`, the runner exited successfully, the input profile
was restored, all declared channels passed their manifest hashes, and the
race checkpoint stream reached tick 400. The scenario is course 0, Easy, one
human plus seven CPUs. The capture uses the original plan's untouched default
computer-count slider and captures 400 race ticks. The plan records
`expected_money=10000` for slider coordinate x=386; later setup/RNG research
identifies that coordinate as the $11,000 setting. The offline CPU comparison
does not adjudicate this setup-price discrepancy.

`analysis/qa_harness/versus_grid.py` feeds each Original checkpoint and CPU
decision input to the native decision shadow, without feeding recorded CPU
commands to the shadow. Schema `mcr.versus-grid-cpu.v1` compares 217 projected
controller fields across 402 decision samples (initialization plus ticks 0
through 400), with strict bit equality. It reports **PASS**: no first
divergence, all 402 samples match, and maximum numeric error is zero. Applied
control validation also reports **PASS** for 21 projected steering, throttle
and button fields at every sample, with no bit differences. The adapter checks
the captured controller and latch call order and vehicle write footprint
before admitting these comparisons.

Nearest-target participant identity and candidate count are included in the
controller projection. The adapter additionally resolves the Original
controller's candidate pointers into roster slots and compares the nearest
slot exactly at all 2,814 CPU/tick samples; this reports **PASS** with no
identity mismatch. It records a digest of the complete Original candidate
ordering, while native decision state exposes the selected nearest slot rather
than a complete candidate list.

The Original full checkpoint oracle has no health or damage-cause transitions
in this 400-tick window. The ordered vehicle-pair hook contains 1,200 rows and
reaches its declared cap: 42 complete 28-pair passes plus 24 rows of the next
pass, ending at tick 41. The last fully covered pair pass is tick 40; tick 41
is partial. No ordered damage transitions appear in the retained prefix. Damage
parity is therefore **NOT EXERCISED**; the truncated pair trace cannot
establish that no later interaction occurred. The original collision channel SHA-256 is
`18358cf812b584007cb2248f98f4f33f661f29f38dfbf9bb9cf11eff093fb76a`.

The reproducible offline command, from the repository root with the local DAT
and capture available, is:

```sh
python3 -m analysis.qa_harness.versus_grid --phase offline --local \
  --shadow build/mcr14-release/mcr_versus_grid_shadow \
  --dat /mnt/asphalt/datfile.dat \
  --json analysis/raw/mcr14/versus-grid/offline-shadow-report.json
```

The admitted report records plan SHA-256
`7793edc6360f3d984ac0353f179b8b38c032608c59154e58d4630d11048d3d9d`,
shadow SHA-256
`27a9af7e14c459595178f1e6f910f20e05f64b64a07b08f375d36bdd83bc14cf`, and
input SHA-256
`3d07f1af9271b0d197b049d2eca6ff6e59348c5115236d4fad6847bd057dcbab`.
The complete JSON report is retained locally under ignored
`analysis/raw/mcr14/versus-grid/offline-shadow-report.json`.

### Live max-roster comparison status

The live adapter path constructs the one-human/seven-CPU production
`RaceDrivers` roster from the captured models, paints and loadouts, checks the
setup RNG trace and roster, then compares the 402 native decision calls,
applied controls, all-driver observations and states, and ordered damage. The
first production-core live attempt used binary SHA-256
`959699910299ff5f7c76a3cf33e1c09b84187803d584491258bbfd04a982d909` and is
**DIVERGED**. Setup RNG matched all 270 draws. Offline decision, applied-control
and nearest-target subreports passed. The first live decision mismatch was
tick 360, CPU5, controller `+0x234` score (Original 0, native
0.144602969288826). The input comparison already differs at tick -1 for CPU1's
view of P0 field `+0x7cc` by one `f32` ULP. These failures are retained in
`analysis/raw/mcr14/versus-grid/live-core-report.json` and do not establish a
cause for the tick-360 decision divergence.

The roster subreport found twelve field mismatches. P0's captured model-0
parameters are base levels (top speed 5.0, lateral threshold and acceleration
9.0, nominal speed 2.2477453, health 60), while this attempt incorrectly used
the Time Trial +2 engine/+2 tire defaults. That QA setup assumption has been
corrected to model-0 levels 0/0/0, pending a rebuild and repeat. Three CPU
loadout mismatches remain for the roster implementation to resolve: CPU2 has
an extra item/capacity absent from the Original car row, CPU5 has a rear item
absent from the Original row, and CPU7 has a front item absent from the
Original row. The other captured models, paints and profiles match.

The state subreport's first mismatch was the initial P0 speed, attributable
to the incorrect harness upgrade levels above; it is not reported as a
production-state finding. The ordered damage subreport found no health/cause
transition in the complete Original oracle window and no event in the fully
covered pair passes. It reports **NOT EXERCISED**: the trace is complete only
through tick 40, has a partial pass at tick 41, and cannot establish later
ordered damage parity or blocked-request parity. The updated adapter compares
ordered collision requests only through the last complete pair pass and uses
full-window health/cause state for later ticks.

A temporary preparation binary was also used only to validate the live parser
and report shape. It fails setup RNG and captured initial roster/state by
design; its overall **DIVERGED** result receives no parity credit. Its report
is retained separately at
`analysis/raw/mcr14/versus-grid/live-prep-diagnostic.json`.

At the time of this first live report, the QA P0 correction, bounded damage
coverage logic and roster fixes were still pending rebuild. The subsequent
rebuilt-core live result is recorded below.

### Rebuilt core and strict repeat

After correcting the harness P0 loadout to model-0 levels 0/0/0 and rebuilding
the core shadow target, the primary and independent-repeat comparisons both
report **PASS**. Producer SHA-256 is
`57f447b592b168047bacb6c82bd552137d30272c660da11785b76d09e9cad745`; both live
exports have SHA-256
`8b9dcdb46baf709156c0c05e12040add49503b750c2604726f302c7c4d224d25`. The
strict repeat checker also confirms different Original runner IDs and the
only declared plan changes: `independent_repeat` false to true and screenshot
timing 44 to 15 seconds. Its five declared streams (commands, controller,
oracle state, oracle RNG and telemetry) match byte-for-byte. Primary and repeat
plan hashes are `7793edc6360f3d984ac0353f179b8b38c032608c59154e58d4630d11048d3d9d`
and `eccfd2fbb75fc0ad3c5690bcd7f7e7b596b2aa3b58711047188fa76e845eb496`.

For both captures, setup RNG matches all 270 draws; the eight-car roster and
loadout match; the decision projection has 217 fields across 402 samples with
strict bit equality; the applied-control projection has 21 fields across the
same samples with strict bit equality; and all 2,814 nearest-target participant
identities match exactly. The live observation projection matches across 402
samples and 875 fields, with maximum absolute error `6.661338147750939e-16`.
The state projection matches across 403 checkpoints (`-2` through `400`) and
296 fields, under the existing bounded-state policy, with the same maximum
absolute error. No first divergence was found in these compared windows.

The ordered-damage result remains **NOT EXERCISED**, not a damage-parity pass.
The Original pair trace retains 1,200 rows, 42 complete pair passes and 24 rows
of a partial pass. The adapter compares ordered collision events only through
tick 40; tick 41 is partial. Neither the Original full-window health/cause
oracle nor the native run recorded a transition/event. The report also records
zero native projectile events and zero native collision events after the
complete pair window. Later ordered-event parity and blocked-request parity
remain unverified.

Reproduce the final primary, repeat and strict repeat-channel checks with:

```sh
python3 -m analysis.qa_harness.versus_grid --phase offline --local \
  --shadow build/core/mcr_versus_grid_shadow --dat /mnt/asphalt/datfile.dat \
  --json analysis/raw/mcr14/versus-grid/offline-core-after-setup.json
python3 -m analysis.qa_harness.versus_grid --phase live --local \
  --shadow build/core/mcr_versus_grid_shadow --dat /mnt/asphalt/datfile.dat \
  --json analysis/raw/mcr14/versus-grid/live-core-after-setup.json
python3 -m analysis.qa_harness.versus_grid --phase live --local --repeat \
  --shadow build/core/mcr_versus_grid_shadow --dat /mnt/asphalt/datfile.dat \
  --json analysis/raw/mcr14/versus-grid/live-strict-repeat-after-setup.json
python3 -m analysis.qa_harness.versus_grid --phase offline --local --repeat \
  --shadow build/core/mcr_versus_grid_shadow --dat /mnt/asphalt/datfile.dat \
  --json analysis/raw/mcr14/versus-grid/offline-strict-repeat-after-setup.json
```

Full JSON comparisons and the captured native stdout are retained locally under
ignored `analysis/raw/mcr14/versus-grid/`. The live result covers this one
course, Easy difficulty and the captured one-human/seven-CPU setup; it does
not certify other Versus settings or prove damage parity without an observed
damage event.

### Latest core rebuild

After a subsequent core rebuild, the same four comparisons were rerun. The
latest producer SHA-256 is
`1ad60731ba5e023c5a92bb94bf16f9689bf1500378792ab5175c026e3654de49`. Primary
offline, primary live, strict-repeat offline and strict-repeat live all report
**PASS** with the same comparison counts and no first divergence. The primary
and repeat live exports remain byte-identical at SHA-256
`8b9dcdb46baf709156c0c05e12040add49503b750c2604726f302c7c4d224d25`; all five
strict-repeat channels still match byte-for-byte. Damage remains
**NOT EXERCISED**, with the complete pair window ending at tick 40 and tick 41
partial. The latest JSON reports are `offline-core-final.json`,
`live-core-final.json`, `offline-strict-repeat-final.json` and
`live-strict-repeat-final.json` in the ignored local directory above.

## Natural Versus results

R40, Original `20261212T164253Z-3110943`, selector 6, mode 0, English
profile Alpha, one Easy CPU, 11,000 credits, course 0, one lap, seed
10000, both model 0. The P0 script SHA-256 is
`ac0c5341d5caac23d678f4e8cc572de2936fe7fb834414971ace85b5736e13eb`.
The [guide](../../docs/QA-HARNESS.md#native-versus-controller) generates
it from the isolated keyboard pilot. The three menu frames before launch
show Easy with 4/7/10000 before slider edits, the game menu with 1200 after
purchase and the course selector. The 228, 240 and 263 second frames show
Race results, Overall Rating and the game menu with 3100. Two clicks at
319,386 advance the panels. Both rows have zero kills and accidents.

| Row | Extras | Rank | Total | Points | Rating |
| --- | ---: | ---: | ---: | ---: | ---: |
| P0 | 300 | 1600 | 1900 | 1000 | 1000 |
| P1 | 0 | 1400 | 1400 | 600 | 600 |

This is bounded UI evidence. The runner's Wine deadline is 290 seconds
after startup and it remains on the menu (Wine 124, runner 0, profile
restored). The first validator incorrectly expected a false step return.
Its invalid manifest is preserved. The independent R42 UI check against
the saved input, plan, raw outputs and frames requires all ticks 0–3481
and the complete pre-classification finish stream from 499. The first
changed count is at 2883 (1, timer 599), the second at 2936 (2, timer
546), and the last sample at 3481 has timer 1. The outer race loop
exits via 0x41f378. The shim never takes its separate RACE_ENDED step
branch. Commands, controller and state publication are checked through
3200 (3,202 decisions). The separate clean-exit comparison protocols
retain their existing requirements. No certification credit is taken
for this menu run.

### Results data and ranking

Addresses below use the pinned image above. 0x41b059 calls 0x41b1c0.
0x41b260..2b8 reads car +0xb38 (session +0x234b8 plus offset),
8×8 dwords with the diagonal negated. 0x4205a2..ef counts the attributed
victim only before lap completion and finish lock. 0x41b2cf..2fd splits
non-self kills on the victim profile. 0x444f94..9f adds both fields.
0x444fb3..ca negates the diagonal for accidents.

0x41b31d..36f uses car +0x980 (event 0) × 100, the sum of kills × 150
and car +0x988 (event 2) × 500. The last event comes from 0x420aba..af8
when the signed difference of the two unsorted route keys divided by
1,000,000 beats the pair's previous maximum. This uses wrapping 32-bit
subtraction and signed truncation (multiply high by 0x431bde83, SAR 18,
sign correction). 0x41fcc6..d3 zeroes 64 pair words. The +0xb0a exclusion
is assumed clear as in the ordinary setup. 0x444fea..f5 adds the three
terms. 0x41b1d3..254 and 0x41b409..420 assign points 1000/600/400/300/
200/100/0/0 and rank credit 1600 down to 200 in steps of 200. The row
reader uses +0x1c at 0x445015, sums credits at 0x44503f..5e and reads
+0x0c points at 0x445075. Nonzero accident, kill and lap-lead columns
remain static and synthetic evidence.

0x419aa5..b59 adds rows at +0x305c to cumulative +0x315c, credits four
money fields to participant +0x4c and points to +0x50. Template 0x7c
at 0x419e47 uses 0x444750 and 0x444d30. Template 0x87 at 0x419ed5 uses
0x436e60. 0x43736e..97 exchanges adjacent rows on strictly smaller
cumulative points. Equal scores retain participant order. Mode 6 skips
the season gate. 0x41b44d..79 maps the next starting slots by place
([descriptor copies](MCR-10-START-GRID-QA.md)). This second grid is
instruction-derived. 0x41c08a..b0 copies CPU names from the executable
table via 0x44f990. Native uses generic numbered labels to stay independent
of the executable. Automatic later CPU spending, other names and emblem
mapping, and the exact original cancel route remain open.

### Paired menu, lifecycle and effect checks

Original Hard `20261212T163711Z-3105049` adds 1660, 2960, 3000 and
3120 post-HUD requests to V6 at existing stride-20 boundaries. The
four command, controller, oracle and RNG channels match V6 byte for
byte. Telemetry differs at exactly 512 × tick + 6 for those four
records, bit 3 as set by `should_capture_sim_tick` and
`append_telemetry_record` in the pinned shim. R41 checks the expected
bytes positively, including refusal of any missing or additional flag.
At 3000 the destroyed P0, nearby P1, second-place indicator and map
agree visually. Flame count, palette and placement differ. Original
post-HUD and native presentation clocks have different labels. The
grid compares Original 409 to native 410. The nominal 3000 pair
is not pixel-registered. Smoke overlap, effect timing and the audio
mix remain separate questions.

R44 dev binary SHA-256
`440afb32512824795f1b0e944d0188ea8d6e4cc1db985a12d8b01594a81e074d`
ran the Easy P0 input (native spans SHA-256
`b553fb9225549da044d4ef3992a76c55b2af4b8aca6a985a70e314dde1e886ba`).
It reached the end after 3482 steps, logged both numeric rows above,
displayed 3100 in the game menu, started a second race in the same
process and cancelled. The first saved difficulty copy still had
Medium selected. The later sequential frame 14 shows Easy before the
slider edits. Paired captures agree in layout, score, order and credit
balance. CPU naming and the second emblem differ. Native does not
include the pointer overlay in all captures.

R47/R50 dev executable SHA-256
`9ea6c341032a030f480055b766bd1b2a54248e32838af1a9ab261b2a283254ce`
passed all six private Xvfb sessions with pause, resume and a second
launch. Reproduce with [the script](../../docs/QA-HARNESS.md#native-versus-controller)
using a different ignored output directory each time.

| Options beyond defaults | Required result |
| --- | --- |
| `--finish "$d/p0.txt"` | Easy P0 finishes, 300/1900/1000 and 0/1400/600, new balance 3100, two panels, menu, Start and relaunch |
| `--level hard --observe` | P0 inactive at 3000 and active at 3120, P1 locked by 3960 |
| `--computers 7 --idle` | Eight cars with all seven CPU states updating, fourth place yellow in the opening frame |
| `--computers 7 --level medium --money 10000 --laps 4` | Default roster, laps, level and budget |
| `--computers 0` | Solo grid with empty CPU list |
| `--money 162000` | Purchased high-budget roster survives relaunch |

In each cancel case the script opens the selector again and compares
both launches' setup rows. The R47 Easy menu (after the delayed redraw),
result, rating and return images agree byte-for-byte with the inspected R44
frames. R50 Hard tick 3000 reproduces R44's frame. The grid comparison
resolves the earlier red fourth-place ordinal. These checks use the actual
production renderer and navigation with diagnostic input limited to the
human and a fixed setup seed. No captured controller commands drive the
other rows.

## Hard course 0 shadow and audio regression

**R53, native reproduction.** On `e6d39f0`, a four-lap Hard race with
the Stallion (model 7, paint 8, resource 339), seven computers and
162,000 credits exited with `race opponent ground shadow exceeds its
bounded surface or runs`. The owner reported over 100,000 credits.
The exact amount, input, seed and upgrades were unknown. The
[reproduction](../../docs/QA-HARNESS.md#native-versus-controller) uses
seed 10000 and a keyboard pilot for the human only. The initial R50
graphical cases tested a full grid on Medium or Easy and the high
budget with just one computer. The headless sweep did not draw shadows.

The GCC Release build with `-O3 -DNDEBUG` reproduced the exception with
both paints 0 and 8. The last logged audio tick was 3330. A diagnostic
build on the paint-0 replay reported the shadow at top 458, 11 rows of
visibility runs and the first missing row at 469. The actual surface
was 640×480. The road is only 640×460. The lower 20 rows contain the
status strip. The renderer incorrectly clipped the quad to the entire
frame, so an opponent straddling the bottom boundary could shade the
HUD or fail the row check. Keep the checks and restrict shadow spans
and car sampling to the road. The `native-renderer-ghosting` test
translates this quad upward by 20 rows in a smaller fixture and
requires both visible darkening and an unchanged strip.

**Audio trigger correction, static.** The previous
[round 14 inference](MCR-13-OPEN-ITEMS-ROUND14.md#12-key-362-tracked-segment-record-fun_0040c9f0)
missed the enclosing equality check. Addresses below are VAs in the
pinned executable above, image base `0x400000`.

* At RVA `0xc9f0`, the accepted kind-2 crossing increments laps
  at `0x40cc1e..2b`. The branch at `0x40cc4c..4e` skips the finish
  sound unless the new count equals the requested laps. The separate
  nonfinish path may request 419 if byte `+0xabd` is set. Its audio
  remains outside this correction.
* The fourth argument at `0x420014..1c`, `0x420057`, `0x42009f`
  is the roster size from `+0x40ffc`. RVA `0xd440` copies it from
  `[ebp+0x14]` to `+0xac0` at `0x40d4d9..e2`. A single car skips
  this sound. The separately scheduled key 363 at `0x4213b6` is
  gated by mode 1 at `0x421376..7d` (Time Trial).
* RVA `0x201b0` visits crossings at `0x420685` before ranking.
  At `0x420a66..99` the coordinator writes the new rank for the
  sorted participant, then copies the low byte of the current row
  from `+0x41460 - 0x448 = +0x41018` into that car's `+0xb98`.
  A later write to the rank array can leave the preceding value in
  the copy. At `0x40cc63..73` the signed byte selects key 362 below
  the last rank and 363 otherwise. Only 362 gets the rank-dependent
  volume byte at `0x40ccf5`.
* Both finish branches supply coordinates. The viewer now uses
  explicit positions when starting voices and updating them, including
  shots and impacts (`0x411794..ab`, `0x4126bc..d4`, `0x412960`).
  Versus uses the firing car for launch attenuation. The precise muzzle
  offset and audible mix remain unverified. The viewer retains local
  countdown cues and avoids duplicating destruction or Time Trial
  sounds alongside the Versus events.

**Observed native results.** Private logs under `analysis/raw/mcr14/hard/`
retain the failing `pre1`, `pre8`, diagnostic `trace`, corrected `post8`
and repeat `verification` runs. In ticks 0–3330, 3,615 requests fell
to 282. All 3,331 spurious key-362 requests and two duplicate local
destruction requests disappeared. All 224 sampled driver rows from
before the exit agreed. Both corrected sessions reached tick 11306,
results, rating and a second start. All 784 logged driver rows agreed
between repeats. Both had 773 first-race requests, including 362 at
6160/7109/7588/8052/8304/8463/9117 and 363 at 10706. These are
native request logs with SDL dummy audio. There is no acoustic
comparison with the original or the owner's device.

| Local artifact | SHA-256 |
| --- | --- |
| Failing release | `c43bbd307c5be939735163544b8fd20f7f9f6389725699a6547e0a1fe393b7fd` |
| Corrected release | `46cd8c0918d18653d1d35f1cc2eb0cbe7882493bcb5370340befa6c8f019d2d7` |
| Human script | `74960062dacfed533f37222bf93bd06a9893d20472232c6b19e396e918f32030` |
| Failing requests | `f2be19c734f3a34d39c322a91c73980d4be73704c48d8812890424698c10625f` |
| Corrected first race | `b16a91645ed1978fcaf0c64089faebea61af3747a4351747548629d654f25eae` |

The local correction passed 6/6 focused Release checks (including
`native-renderer-ghosting` and `combat-audio-local-asset`) and 31/31
focused core checks (including all 20 CPU cases). R53 reran the
[unfiltered certification suite](../../docs/QA-HARNESS.md#run-a-comparison-suite)
on the rebuilt core with the same 74 cases, H1–H6, N1–N4, E1–E4
and 11 strict repeats as R51. All passed, exit 0, `certified=true`,
no invalid or divergent cases. The private `mcr.oracle-suite.v1`
report `r53-certification.log` SHA-256 is
`2c1f21751048d9a35a2f13ca3db166df2e559fe1ab2cf7118c077853d7767205`.

## Vehicle loops and wheel trails

**R54, original instructions.** The executable and DAT hashes are at the
top of this note. RVA `0x201b0` visits each driver at `0x420651..0x4206e4`
with stride `0xbb8`. It calls RVA `0xb460` for wheel effects, then RVA
`0xc280` for sound. At `0x40b61a..0x40b63b` the first sliding tick
seeds four points at driver `+0xb10`. The calls at `0x40b64f..0x40b695`
pass each point and its phase byte at driver `+0xb31`, advancing the
two addresses by eight and one respectively. Each car owns four pairs.
The [loop record mapping](MCR-11-2-RACE-AUDIO.md#continuous-vehicle-loops)
at RVA `0xc150` uses 365 at `0x40c1af` and 370 at `0x40c1e9`.
The engine branch at `0x40c7bd..0x40c807` reads the driver's position
and updates its record. See also the [volume law](FRONTEND-AUDIO.md#race-voice-level).

**Native defects.** R53 still selected loop clips by vector index. The
engine read entry 5 (365) and the skid read entry 4 (368). The earlier
queue tests checked frequency and gain upstream of this error. The
viewer now preloads and plays clips by DAT key. Engine 370, skid 365,
Nitro 380, EMP 415 and hazard 417 follow each driver independently.
A stolen mixer slot loses its old owner. Equal-priority loops keep
their playback cursor. The local engine and one-shots take priority
over distant loops. When several opponents play the same loop, the
viewer divides the loudest opponent's gain between them in proportion
to their individual attenuated gains. This is a native choice to keep
synchronized copies from overloading the mixer. The local car's gain
is unchanged. DirectSound channel selection and mixed output parity
remain unverified.

The shared mark pool previously keyed its renderer history only by
wheel number. Each new line now carries the participant that emitted
it. The viewer retains an independent endpoint in course coordinates
and a separate raster phase per wheel per driver. Only consecutive
ticks can continue a trail. The shared raster pool, lifetime policy,
camera projection, local wheel numbers and replay digest are unchanged.

**Observed native results.** Repeat the [Hard Stallion regression](../../docs/QA-HARNESS.md#native-versus-controller)
with the R53 human input above. The private `analysis/raw/mcr14/car/`
directory contains the native captures. For the idle comparison, the
first 8,192 left-channel samples of each 48 kHz SDL disk capture were
fitted against linearly interpolated raw mono PCM at 13,913 Hz.
The pilot begins after this window.

| Build | Best matching DAT key | Correlation | Samples at full scale |
| --- | --- | --- | --- |
| R53, `pre` | 365 | >0.99999 | 0% |
| Independent engines before balancing, `unbalanced` | 370 | 0.98907 | 19.62% |
| Balanced engines, `final` | 370 | >0.99999 | 0% |

The corrected idle gain was 0.43365, consistent with 0.22568 for P0
plus 0.20797 for the nearest engine. Full-scale peaks still occur in
the longer capture including countdown tones and other overlapping
sounds. These recordings measure native SDL output only. The optional
smoke check uses a shorter 4,096-frame window before the first tone.
It rejected both faulty recordings. The canonical audio asset test
also checks the decoded tire sample, pitch, gain and synchronized grid.

The four-lap run reached results, rating and relaunch. The 784 sampled
driver states and 773 first-race cue requests agreed with R53. All
58,924 raster segments used the expected start for their driver and
wheel. Replaying the old cache rule on the same ordered emissions
would connect different drivers 18,164 times. The maximum span on
either axis was 4,283 pixels with that rule and 15 after correction.
The long lines over grass at tick 1800 disappeared. The status strip
was unchanged in all eight sampled frames. The first-race trail CSV
SHA-256 was `978bbdbe9a7df52bad5c35d96203ce168c5dadb72e70295a371ec16c7571817a`.
The local Release executable SHA-256 was
`f32961330053ef6dec2953131773f6dd4b9cf81f6131442594f62dfd7a4fca19`.

## Stallion launch and Nitro exhaust

**R55, native integration.** The exhaust renderer consumed a car
published only by the Fun practice low-health callback. Versus did
not populate it. The corrected viewer uses the current presented
player and the individual Versus opponent states, including their
own layer and nozzle geometry. The [existing emitter](MCR-13-NITRO-FLAME-EMITTER.md)
at RVA `0xb9c0`, VA `0x40be41..0x40c0f8`, selects frames by nozzle
sample. The motion comes from fresh position draws each scene update.
The comparison with the original's second viewport and exact depth
order remains open. No change to the vehicle force or control laws.

The [garage launch checks](../../docs/QA-HARNESS.md#native-versus-controller)
use course 0, model 7, paint 8, Hard, 162,000 credits and seed 10000.
The upgraded paths buy five motor and five tire levels, leaving armor
at zero. Nitro adds a single charge. P0 accelerates from tick 360.
A snapshot at tick N covers completed simulation ticks before N.
The inputs reach the same model-7 [upgrade formulas](MCR-13-UPGRADE-FORMULAS.md)
and [motion](MCR-13-UPGRADE-DRIVE-PARITY.md) as the other vehicles.
The motor raises drive power from 3.8000 to 8.3313. The combined motor
and tire levels raise the lateral threshold from 10 to 12.4917.

| Native run | Speed after 0.5 s | Speed after 1 s |
| --- | ---: | ---: |
| Stock, no opponents | 1.76580 | 2.79371 |
| Upgraded, no opponents | 3.39172 | 4.05540 |
| Upgraded, seven computers | 3.39172 | 4.05540 |
| Upgraded, Nitro at 0.5 s, no opponents | 3.39172 | 4.60771 |
| Upgraded, Nitro at 0.5 s, seven computers | 3.39172 | 4.60771 |

These are planar velocities in simulation units per second, measured
from the frontend in `analysis/raw/mcr14/speed/`. Five CPU cars also
had motor level five. P0 led the upgraded non-Nitro launch at tick
480. The fastest CPU measured 4.0543. The stock full grid had contact
before tick 420, so the stock baseline uses the solo run. No player
speed penalty reproduced on this straight. The comparison does not
cover cornering, longer fights or frame pacing on the owner's device.

Both Nitro runs consumed one charge. At ticks 420–424 the exhaust
appeared and changed in consecutive images. A separate paced full-grid
repeat passed the same check. The four-lap Hard regression still passed
through results and relaunch with identical 784 sampled driver states,
773 cue requests and 58,924 tire segments. Local Release `-O3` SHA-256
`2137b72d67909827f1d0e5ce95433e0dd6ec4da60242356df5a7bb90670e1ebe`.

The local checks passed 39/39 focused core tests, including the
canonical upgrade drive and audio checks. The rebuilt simulation core
also passed the unfiltered `mcr.oracle-suite.v1` certification profile,
74/74 on H1–H6, N1–N4 and E1–E4, including all 11 strict repeats,
`certified=true`, no invalid or divergent cases. Private report
`r54final-certification.log` SHA-256
`54338eac810f3175fcd330e195cf00e9500bc689b624a74e90a41fabbdf7d9d3`.
The subsequent viewer and scripted input changes are outside that
simulation comparison and were tested through the frontend.
