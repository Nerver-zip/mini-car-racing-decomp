---
title: "MCR-15 contact, reactivation and cross-race steering"
summary: "Diagnostic failures, instruction checks and bounded regression evidence for a volcanic jump, retained steering, barrier seams and height queries."
category: evidence
status: in-progress
tags:
  - mcr-15
  - championship
  - physics
  - evidence
---

# Motion across track and race boundaries

All addresses below are virtual addresses in the owner's Asphalt Duell
executable, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Subtract the image base `0x400000` for RVAs. The DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The two campaign diagnostics used ordinary keyboard spans. Loading an
earned promotion isolates the final league from an uninterrupted season.
Where the runner failed, the individual samples below explain the next
investigation. Those runs cannot certify an entire race or league.

## Race 45 on the volcanic course

**Observed.** Single Player Easy run `20261213T205010Z-144385`
matched the first 44 result tables. After race 45, CPU row 2 held 6,710
credits in the executable and 6,810 in the initial native run. The next
race reached the 60,000-tick bound. The runner reported an invalid exit
and restored the profile. On course 24, after 693,237 earlier samples,
row 7 yaw first exceeded the motion budget on tick 4139. Its difference
was about 0.029599 radians. The strategy was to find the first change in
the input to the turn before inspecting the award code.

**Instructions.** The setup path in `FUN_0040d440`, including
`0x40d613..0x40d6a3`, resets the spin flag and timer at `+0x889` and
`+0x890`. The increment at `+0x88c` survives. Both the object contact
at `FUN_0040efd0` and volcanic terrain can set it. The airborne
theme-9 path at `0x408883..0x40897c` skips a new launch and still
decrements the timer and adds this field to `+0x894`. This is state
of the reusable participant record. The grid and the keyboard bindings
can change independently.

**Direct observation.** A separate read-only observer in
`20261214T004149Z-584850` repeated the input through the start of race
46. Its DLL SHA-256 was
`adf37bd2173370cb9132d7befacca36ebe5f7d0375c52a6cd9b4a1f2d6c422b6`.
The observer read each row at tick zero, at changes to the increment and
for row 7 on ticks 4135–4155 of race 45. The 574 records include 368
start samples, with 193 nonzero values. Row 7 received −1 at race 38
tick 12337. All seven subsequent starts through race 45 retained −1.
On tick 4139 the car was airborne on surface 1 with timer −1, smoothed
steer −2 and target +1. The private spin stream SHA-256 is
`04321a721b2cf3d89a797cb58b663e3bdeda89144c3dd84cbc0fb021780f2018`.
The native diagnostic matched all 574 race, tick, row and increment
tuples after the following two corrections.

1. `RaceDrivers::carry_grid` and `make_race_driver` retain the
   increment in the same `VersusGridState::Driver` as the prior face
   and route. A fresh grid defaults to zero. This field does not enter
   the profile file.
2. Carry alone left 6,310 credits on CPU row 2. The first jump error on
   row 5 was already about 3 × 10⁻⁸ in vertical speed at 1699.
   An aim decision for row 7 at 1896 used that nearby car. Velocity
   exceeded 10⁻⁶ at tick 4402 and the volcanic increment at 4451 was
   −0.048 instead of −0.0475. `0x40891b..0x40893f` multiplies by the
   binary32 constant 0.88, divides by 800, multiplies by the speed
   rounded at `0x408931` and divides by 3. The factor stays on the
   stack until the argument store. `FUN_0040d190` rounds sine, the
   planar projection and their product separately before adding the
   argument and storing a QWORD at `0x40d1d7`. The shared
   `OriginalVehicleState::launch_vertical` also serves the Jumpjet and
   mine callers at `0x40b2a1`, `0x40fd3f` and `0x40fe6c`.

The private course-24 diagnostic on the corrected implementation
compared all 14,229 samples across eight rows. Maximum continuous error
was 1.7763568394002505 × 10⁻¹⁵. This diagnostic omitted the place and
resource columns because they were unavailable in that native probe.
The regular league comparison requires both.

## Cancelling barrier normals on Moon course 38

**Observed.** Loading the earned Easy H promotion for pilot 24 led to
the first diagnostic `20261214T001039Z-521583`. The first three races
reached their expected ends, then the fourth ran out of input. The run
is invalid. At tick 2330 on row 6 a contact on an already inactive car
reduced health from −1 to −7. At 6365 the same row was active near
(−5.04946, 3.86515). The stored health became 119 from 127. On 6366
the car was destroyed with its own row as the source, health −1 and
timer 120. It reactivated on tick 6486.

**Instructions and inference.** The coordinator calls `FUN_0040a0a0`
at `0x42032f` before `FUN_00409650` at `0x420344`. At both sampled
seams the native normal accumulator was exactly (0, 0). The original
takes its length at `0x409a4e` and divides without a zero guard at
`0x409a76` and `0x409a82`. The unordered comparisons at
`0x409bf1..0x409c19` and `0x409c59..0x409c6a` select ratio −1 and
head-on term zero. This leaves the speed component of damage active.
The following active update reaches the fatal ground comparison at
`0x40a5c3..0x40a637`. An inactive car instead keeps the pose until
reactivation. Ignoring the contact loses both damage and the spark draw.

The reference stream contains 11 exceptional intervals over five rows.
Nine active impacts each lasted 121 samples. The two inactive intervals
lasted 114 and 106, for 1,309 affected row samples. On impact XY contain
the negative x87 indefinite `0xfff8000000000000` and horizontal velocities
contain the positive form `0x7ff8000000000000`. The next active step
publishes positive signs throughout XY, horizontal velocity and ground
height. There are 1,080 such height samples. The inactive path keeps
the first pattern and a finite height. Yaw remained fixed.

**Native representation.** `BarrierPose` distinguishes valid positions,
undefined XY and undefined ground. Simulation and presentation keep a
finite position for safe indexing and rendering. The circuit recorder
emits explicit signed tags for the exceptional fields.
`circuit_records.barrier_values` checks the exact original bit patterns,
position in the stream, participant, duration and sign separately from
the finite motion channel. Unexpected nonfinite numbers, partial tuples
and unrelated fields fail. This is a bounded representation of the
observed state. It does not establish how every original renderer and
collision consumer handles a NaN.

## Reactivation and terrain precision

The next invalid diagnostic `20261214T002815Z-555839` reached course
38 tick 18635. On tick 16001, one update after row 3 reactivated, yaw
was 1.57099420865 in native and 1.57059853236 in the executable.
`FUN_0040ab00` zeros EBX at `0x40ab0f` and stores BL to `+0x7a4` at
`0x40ab78`. The common `OriginalVehicleState::reactivate` resets the
steering direction while keeping the input poll and damage clock.
Mode-specific placement and lift stay with the caller. The new maximum
difference on those 18,636 samples was 1.6222624577011402 × 10⁻⁷ in
height.

`FUN_0044cf80` spills mapped X at `0x44cfaa`. Mapped Y remains on the
x87 stack across the conversions at `0x44cfc6` and `0x44cfd3`. The
Y remainder first spills at `0x44cfee..0x44cff0`. The integer bounds
check follows truncation toward zero. The corrected mapping reduced
the maximum to 1.4210854715202004 × 10⁻¹⁴ in the same diagnostic.

## Turning on the Moon

**Observed.** The first loss replay from an earned H save
(`20261214T004004Z-581207`) timed out during race five, course 39.
The first four finishes agreed. Under the same keys in race five,
row 1 first exceeded the circuit motion budget at tick 19405. Its X
velocity differed by 1.0247371875493627 × 10⁻⁶. At tick 22724 the
two simulations chose different faces, 174 and 175. Both checks use
the existing policy of 10⁻⁶ for motion and exact discrete fields.

**Instructions.** In `FUN_00408590`, the neutral and sliding branches
compute their pitched forward vector at `0x408a56..0x408a97` and
`0x4091f0..0x409231`. The trig calls return on the x87 stack. Each
horizontal product precedes the QWORD store. In the steered grip branch
at `0x4090c8..0x409102`, each unpitched component is stored first and
then used for velocity. At `0x408d26`, the call to `0x452750` computes
the steering sine with FSIN at `0x452782`. FABS and FMUL by speed at
`0x408d2b..0x408d2d` precede the division and addition at
`0x408d3d..0x408d45`. The store at `0x408d39` spills the divisor.
The [CRT precision evidence](MCR-13-PROJECTILE-SLOT-STATE.md#81-control-word)
supports 53 significant bits for the multiply. The trig result itself
can carry more bits into that operation.

**Diagnostic.** A native probe for row 5, tick 12969, isolated the
steering term at speed 2.7515567941343826 and angle 0.074379180926337898.
Rounding the sine to binary64 before multiplication gave a total loss of
`0x1.dfd2c7d095b58p-7`. Using the x87 product with control word `0x027f`
gave `0x1.dfd2c7d095b57p-7`. Y velocity after drag changed from
1.9517249161765513 to 1.9517249161765515. These intermediates come
from the probe. The runtime ledger samples the complete vehicle update.

**Native scope.** Both pitched branches now use one helper. The
implementation keeps the sine in `long double` for the speed product,
then divides the rounded result. Native x87 and portable Linux probes
produced the same new input journal. Motion stayed inside the budget
through tick 21863 of the incomplete capture. At 21864 the regenerated
pilot steered right while the old keys were neutral, which ends the
common-input interval. Independent runs with the new keys are required
for a league comparison. This diagnostic establishes no bitwise claim
for every host math library, particularly where `long double` has only
53 significant bits.

## Regression coverage

The asset-free flight tests check a flat launch, a pitched launch,
terrain bounds and the two sides of a rounding boundary. With the pinned
image, the prepared comparator executes the original terrain caller on
81 grid samples and the volcanic block at `0x408906..0x40896a` for all
256 velocity bytes. The latter includes the call at `0x408942`. Only
the input to that block is prepared. Both output stores must agree
exactly. The full flight comparison also includes the ordinary and lunar
controls described in [MCR-15-MOON.md](MCR-15-MOON.md).
`test_moon_turn_drag_rounds_the_product` removes the drive and friction
impulses to check the diagnostic velocity. The one-bit Y assertion
requires a host with extended precision.

```sh
cmake --build --preset core
ctest --preset core --output-on-failure -R 'flight|vehicle-collision-pass|original-physics|time-trial-session'
python3 -m unittest tests.test_circuit_ledger
python3 -m analysis.qa_harness.championship_flight build/core/mcr_championship_flight_tests
```

## A stalled keyboard pilot on the first Moon race

**Observed in native simulation.** From a new Medium campaign with
three local drivers, seed 10000, pilot profile 24 and no trade, all
three humans reached H. On race 71 only the driver in row 0 missed
the 60,000-tick limit. Extending the private diagnostic to 180,000
ticks left that driver on segment 90, checkpoint 3, lap 3. At both
25080 and 179880 the pilot requested acceleration, the car was on
the ground, its X coordinate was about 2.516 and the wrong-way
counter was zero. The other two humans and all five CPUs finished.

A diagnostic repeated the first 70 race summaries exactly. From the
same simulation just before the tick 25080 input poll in race 71,
it tried short changes to row 0's keyboard mask. Reverse and reverse
with left steering for 60, 120, 240, 360, 480 and 600 ticks each
failed to end the race by tick 36000. Reverse with right steering
(mask 10) for ticks 25080–25199, then the unmodified keyboard pilot,
reached segment 3 at 25200. Row 0 was placed by 31080 and the race
ended at 31128. The probe changed only key requests. It did not
move the car or alter steering, collision, route or timeout rules in
the game. This bounds a limit of the unattended input sequence.
The original executable has not been compared at this obstruction.

```sh
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
  --local-season 3 --difficulty medium --pilot-profile 24 --seed 10000 --max-ticks 60000
```

### Reproducible alternate start

A second run held all three keyboards neutral until tick 366 on
race 71 only. All 126 log lines before that race matched, including
70 race summaries and the seven sets of eight final ratings. The first
Moon race finished at tick 25692. The three humans reached the last
rating after 1,405,032 updates, including tick zero of every race.
Charlie, Bravo and Alpha scored 3700, 3300 and 3200 on the Moon.
All three fell short of the leading computer's 9600. Native SHA-256
`c56af7baa446b4c4ef100d94ee73fbcdd13aa3d8b42fb880c300fd797f692575`
produced journal
`64be467cd9563cef742205f2a08e2700d156aeb46f147ff358a63b6c124bfbba`.
The [journal checker](../qa_harness/championship_season.py) expects
a defeat, all three notices in participant order, seven promotions
and 80 complete settlements. This is separate from the reverse and
right-steering experiment at tick 25080.

```sh
d=$(mktemp -d analysis/raw/mcr15-medium-XXXXXXXX)
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
  --local-season 3 --difficulty medium --pilot-profile 24 --pilot-start-at 71 366 \
  --max-ticks 60000 --record-season "$d/medium.txt" || test "$?" -eq 1
sha256sum "$d/medium.txt"
```

### Divergence on the original three-player Medium route

Original recording `20261214T114206Z-1144106` reached race 40 on
DAT 19 and exhausted its 60,000-tick capture limit. The runner restored
the profile and returned status 1. The retained prefix contains 39
complete settlements with matching accounts, awards, ratings and
qualification flags. The native pilot finished race 40 at tick 17,678.

The full retained prefix comparison passed all motion and discrete
fields through race 39, covering 637,688 updates. The three keyboard
channels match through the native race-40 finish tick.
The first race-40 motion difference outside the 10⁻⁶ budget is in
row 5's horizontal velocity at tick 518. The absolute errors are
1.264 × 10⁻⁶ in X and 1.339 × 10⁻⁶ in Y. The first discrete
difference is row 7's route segment at tick 842, original 5 and
native 4. At tick 17,678 the original row 0 had zero completed laps
while the native row had four. The runner's stop is therefore
evidence of a different trajectory under the same keys. Its
39 completed races remain useful as a prefix. This run cannot serve
as the full original season or as an independent repeat.

The retained race-40 ledgers agree on row 5's health and damage source
through the first comparison failure. At tick 515 its velocity first
differs in the retained window by about `1.01 × 10⁻⁷` in X, with 58
health and source 6 in both runs. At tick 518 both record another
20-point hit attributed to row 6. The original cosmetic trace also
records a vehicle impact draw from `0x412691` (RVA `0x12691`) at that
tick on the pinned executable. The native probe emitted the same first
40 journals as the original native pilot. It records two unblocked
ID 5 hits by row 6 on row 5 at ticks 514 and 515, and one at ticks 516
and 518. The original records the same counts at the draw callsite
and agrees on row 5's health and damage source. Its ledger omits
projectile IDs and impulse vectors.

REA's Ghidra instructions confirm that `FUN_00412650` can call
`FUN_0040d1f0` (RVA `0xd1f0`) at `0x41271c` for a nonzero impulse
magnitude. The callee stores the displacement and norm as float32
before the velocity stores at `0x40d28c..0x40d28f`. This identifies the
path to test. The available original trace cannot identify the exact
arithmetic that introduced the residual. The first over-budget
difference for human row 0 occurs at tick 843 in Y, height and vertical
velocity. The read-only instruction evidence is kept under
`analysis/raw/mcr15/season24/medium40-diagnostic/rea-{impact,impulse}69.json`.

A prepared diagnostic executed the complete `0x40d1f0` routine in
Unicorn with the original CRT's 53-bit x87 precision. All three
velocity results and the grip clear matched the native helper exactly
for 5,000 seeded finite cases with positive impulse magnitudes.
The test samples positions in `[-16, 16]`, nearby float32 hit positions
and incoming velocities in `[-4, 4]`. This bounds the helper arithmetic
on that input set. The race-40 projectile positions and call-time
vehicle inputs still require direct observation. The private report
is `analysis/raw/mcr15/season24/medium40-diagnostic/impulse71.json`.

A read-only diagnostic observer has been built for the call at
`0x41271c`. It records the float32 hit position and magnitude plus
the vehicle's retained state before and after the original impulse.
It observes race 40 at ticks 510–520 and requests a diagnostic stop
at tick 527. Its schema is `mcr.impact-call-diagnostic.v1` and its
DLL SHA-256 is
`0e555093ca733b8505dc9da1b45c327edce2adbe3a2b17c66e286663671400e6`.
The private source, build and contract metadata are in
`analysis/raw/mcr15/season24/medium40-diagnostic/observer73/`.
Compilation establishes no runtime result. Capture and repeat
validation remain pending. The stop bounds a diagnostic prefix.

### Prepared Swarmer constructor arithmetic

A read-only instruction check of `FUN_00411390` (RVA `0x11390`)
identified two float32 endpoint stores at `0x411425` and `0x411434`.
The slot blend remains on the x87 stack after `0x411474`. In the
directional fan branch, each unnormalized direction is stored as
float32 at `0x411541`. The final norm remains on the stack between
`0x41156d` and the direction stores at `0x411586`.

A prepared block execution on the pinned executable compared 100
seeded muzzle configurations with six directional shots each. The
production helper differed on 545 of the 600 directions, with maximum
absolute error `4.6193599700927734e-7`. The isolated corrected helper
matched all 600 positions and directions exactly. It reproduces the
endpoint stores and retains double precision for the blend and final
norm, under the original 53-bit control word. These results concern
the constructor with supplied inputs. A further 324 prepared shots
cover one, two and six shots, both spread branches, and spread values
0, 0.06 and 0.2. The corrected helper matches their positions and
directions exactly too.

The fixed-input replay reproduced all 39 earlier race journals byte
for byte. Its first 1,001 race-40 updates matched the retained original
motion and discrete fields, including the previously failing impulse
window and route decision at ticks 842–843. The maximum absolute
motion error was `3.469446951953614e-18`. The existing comparison
budgets were retained. The extended comparison then passed all
60,000 updates with maximum absolute motion error
`4.440892098500626e-16` and exact discrete fields. It reproduced the
first 39 journals again. Both the corrected native replay and the
original reach the capture limit under these retained controls.
This resolves the observed race-40 divergence within that window.
The complete campaign route and broader validation remain separate
checks.

The shared helper now follows those stores and x87 intermediates.
The asset-free `fun-mode-session` regression pins all six Swarmer
direction vectors bit for bit and checks the unchanged muzzle
position. It passes with the corrected helper. The previous helper
fails those exact vectors. Full core, dev and certification checks
remain required on the combined constructor and spark corrections.

The raw instruction and prepared reports are under
`analysis/raw/mcr15/season24/medium40-diagnostic/spawn76.*`, with the
isolated correction and comparison under `spawn77/`. The fixed-input
native probe under `forced78/` stops after 1,001 updates of race 40.
`forced80/` extends the same retained controls through update 59,999.

A native diagnostic rerun used the same `c56af7b` release and delayed
the scripted launch input to tick 366 in race 40. It retained the
existing race 71 delay. The first 39 race journals were byte-identical
to the earlier native route. Race 40 finished at tick 16,892 and the
season reached the final rating with two local drivers and no human title.
All 80 races finished. The journal is under ignored
`analysis/raw/mcr15/season24/medium40-diagnostic/alternate366.txt`
with SHA-256 `3441414ab5e10c138788adfcc79be88fb831d8b8c646cf6ec432dfab19840523`.
The original has yet to be tested with these inputs.

A second native rerun delayed the first input on race 40 to tick 372,
with the same delay on race 71. It reached all 80 settlements with all
three local seats and ended in CPU victory. It reproduces the first 39
race journals and retains the three-seat capture layout. The journal
has SHA-256 `453514195767dd300ede6886c04f84f146d7ebb2525052849bee33177970569d`
and remains a native input control pending an original run.
The existing season protocol accepted all three input streams, all 80
launches and the 552 planned menu actions for that recording.

```sh
d=$(mktemp -d analysis/raw/mcr15-medium-XXXXXXXX)
build/core/mcr_versus_tracks extracted/asphalt-duell/datfile.dat \
  --local-season 3 --difficulty medium --pilot-profile 24 --seed 10000 \
  --pilot-start-at 40 372 --pilot-start-at 71 366 --max-ticks 60000 \
  --record-season "$d/medium.txt" || test "$?" -eq 1
sha256sum "$d/medium.txt"
```

### Owner immunity after the shooter is destroyed

The revised three-player Medium observation `20261214T175648Z-1409364`
matched 68 settled races and 544 result rows. The original reached the
60,000-update harness cap on race 69, course 33. On the shared inputs,
the first out-of-tolerance state was driver row 2's velocity at tick
731. Both runs recorded damage from row 3 and reduced health from 160
to 120. The native replay logged two Swarmer impacts at Z `0.04`.
Its projectile trace showed immunity still at 1 on the last update
before contact. The owner had been destroyed at tick 725.

On executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
the contact predicate (RVA `0xa680`, instructions `0x40a688..0x40a690`
and `0x40aae6..0x40aaee`) returns false for an inactive driver. The
projectile manager (RVA `0x117c0`, `0x4118f8..0x41192e`) still visits
that driver and decrements a nonzero immunity counter when it owns the
shot. The ground routine (RVA `0x12190`, `0x41236b..0x412386`) allows
descent once the counter reaches zero. Direct disassembly supplied the
instruction evidence. Ghidra could not write its analysis database in
its temporary directory.

`FunFrontProjectileWorld::advance` now reaches the immunity update for
an inactive owner. The existing contact predicate continues to block
hits on inactive drivers. The projectile-owner regression launches a
shot into the shared manager, destroys its owner, and checks the
countdown and descent on a synthetic flat face. It fails on the old
implementation and passes with the correction.

The isolated replay used the same recorded race-69 inputs through
tick 752 and retained byte-identical journals for the first 68 races.
It matched all 328 fields over ticks 704–752 under the existing
`1e-6` absolute motion limit, with exact discrete fields and a maximum
continuous error of `6.999e-22`. All three velocity components matched
exactly at ticks 731 and 733. The corrected replay logged the same
planar hit positions at Z `0.03`, which is also the height inferred
from the original knockback. The focused original call observation
in `20261214T192910Z-1481377` confirmed the three impact coordinates
at ticks 731 and 733 and the velocity at those ticks. The focused
capture and replay agree across the same 49-update bounded window.
The [corrected original season](MCR-15-SEASONS.md#original-observations)
completed all 80 races and passed the separate settlement and ending audit.

### Projectile contact after Moon landings

The corrected three-player Medium journal matched all 80 settlements in
`20261214T195317Z-1507863`. The per-tick comparison of candidate `07c4bcd`
found its first discrete difference on race 72, DAT 36. A cluster fragment
from row 3 subtracted 20 health from row 0 at native tick 3408. The
original recorded the damage and its vehicle-impact draw at 3409. At
tick 14449 a second row-3 fragment subtracted 20 from row 6 in native
while the original held health at 66. Position and velocity agreed at
both ticks. The row-6 health difference persisted until the final rating.

On the canonical executable pinned above, the movement routine publishes
vehicle up at `+0x798..+0x7a0` through the transform at `0x409537`.
Ground contact later updates pitch and roll at `0x40a4f6..0x40a500`.
The projectile predicate at RVA `0xa680` reads the saved up in the
float32 accumulator at `0x40a6be..0x40a6eb`. The comparisons at
`0x40a6f1..0x40a711` accept the vertical band from zero through 0.05.
The projectile manager calls this predicate at `0x4118f8`.

In the baseline native replay the row-0 fragment projected to 0.0362210
with up recomputed from the landed pose and to 0.0923240 with saved up.
The row-6 fragment projected to 0.0300000 and −0.00866533, respectively.
The corrected predicate uses the same stored vector already used by
object contact. The fixture fallback still derives up from the supplied
pose before any movement update.

The corrected replay hits row 0 at 3409 and rejects the row-6 fragment
at 14449. It matches all 328 fields over ticks 3405–3411 and
14446–14452 under the `1e-6` motion policy. The largest finite absolute
difference is `2.168e-19`. The full 80-race native journal digest stayed
`c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99`.
The projectile-owner regression distinguishes accepted and rejected
segments when saved up and the landed pose disagree. Both assertions
fail with the old predicate. The projectile owner, impact, expiry and
object-contact tests pass with the correction. The private window proof is
`analysis/raw/mcr15/candidate95/race69-owner-immunity-trial/moon-health-diagnostic/cached-windows-proof.json`.
