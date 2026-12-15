---
title: "MCR-15 circuit money pickup coverage and open C3 evidence"
summary: "Championship race money events, paired course 0 observations, shared placement, collection and award checks."
category: evidence
status: current
tags:
  - MCR-15
  - championship
  - pickups
  - reverse-engineering
---

# MCR-15 circuit money pickup coverage

## Scope and provenance

- Investigated on 2026-12-13 and 2026-12-14.
- Canonical reference recorded by MCR-14: `AsphaltDuell.exe`, SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- Original evidence reused here is the pinned x86 and bounded Versus capture
  evidence already documented in [MCR-14-CPU](MCR-14-CPU.md) and
  [MCR-14-RESULTS](MCR-14-RESULTS.md). The Championship collections below use new input-only original repeats.
- Native evidence: the asset-free test
  `tests/championship/pickups_test.cpp`, compiled standalone as shown below.
- Scope is the existing shared circuit/Versus pickup path. The two-race ledger checks its use in Championship.

## Original executable evidence reused from MCR-14

**Observed statically** in `FUN_00421920` and its setup caller: initial object
placement is skipped only for Time Trial (`0x4200b9`). The table at
`0x42194e..0x421b40` includes definition 5 at density `0.15f` and definition 9
at `0.10f`; the mode branch at `0x421b2a..0x421b40` selects this table outside
state 2. The setup loop truncates face-area sum times density, samples candidates
with four random words per attempt, and rejects positions near participants or
earlier objects (`0x421b53..0x421d48`, `0x421caa..0x421d13`). The density and
rejection behavior are from MCR-14's static instruction trace; the
[revisit comparison](#repeated-courses-within-one-league) below tests the
result on the Championship path.

**Observed statically** in the definition table built by `FUN_0040f060`:
definition 5 has interaction kind 20, contact radius `0.04`, and cue 418
(`0x40f1c5..0x40f1f7`). The event dispatcher at `0x40fcf2..0x40fe00` calls
`FUN_0040eb50(0)`, consumes the object, then enqueues the cue at
`0x41001c..0x41002f`. `FUN_0040eb50` increments event 0 and its combo, clears
the combo first when its timer is nonpositive, and sets the timer to 180
(`0x40eb68..0x40ebb8`). The movement pass decrements that timer at
`0x4095e9..0x4095fe`.

**Observed in MCR-14 Versus captures:** the Easy CPU P1 in V4 has event 0
count/combo 1 and timer 180 at tick 1042; V1 records a P0 event-0 pickup at
tick 882. This establishes CPU and human pickup examples on the captured
Versus path, not Championship eligibility across all phases or rosters. The
original simultaneous-overlap winner and contention order were not isolated.

**Observed statically** in `FUN_0041b1c0`: event 0 at car `+0x980` contributes
100 credits per pickup (`0x41b31d..0x41b36f`); the row then adds rank credit and
other bonus terms (`0x41b3f0..0x41b420`). This is circuit Versus award evidence
from MCR-14. The Medium ledger below verifies the same arithmetic in Championship.

## Native regression coverage

`tests/championship/pickups_test.cpp` uses a synthetic 100-square-unit mesh and
the shared `FunRefillWorld::initialize_versus` path. With its fixed test seed,
it checks the 15 definition-5 and 10 definition-9 density counts, absence of
definition 10, and that an eighth participant blocks placements within the
one-unit horizontal / 0.15-unit vertical exclusion used by the native builder.
The test does not treat the seed's generated coordinates as original-game
coordinates.

The same test supplies eight ordered targets to `FunRefillWorld::collect`.
It checks that one overlapping object is credited once to the first row, is
removed, and cannot be collected on a later pass; that an active CPU in row 7
can receive it; and that an inactive human is skipped before the next active
CPU collects it. A `0.20`-unit near miss leaves the object present. Definition 5
does not respawn through the native replacement method, which handles only
definitions 9 and 10.

For event publication, the test feeds collected definition-5 counts into the
production `VersusPickupEvent` helper. It models the movement-pass timer
decrement before each later contact: a second pickup with one tick left keeps
the combo, while a pickup after 180 decrements resets the combo and preserves
the cumulative count. It passes that count into `VersusResults::award` and
checks 100 credits per pickup. These are helper-level checks: the test does not
run `RaceDrivers::step`, the Championship result ledger, or a Championship
screen transition.

Standalone command:

```sh
c++ -std=c++20 -Wall -Wextra -Werror -Iinclude \
  src/formats/asphalt_duell_course.cpp \
  src/formats/asphalt_duell_mesh_payload.cpp \
  src/simulation/physics/course.cpp \
  src/simulation/physics/vehicle.cpp \
  src/simulation/original_object_contact.cpp \
  src/simulation/fun_objective_candidates.cpp \
  src/simulation/vehicle_attributes.cpp \
  src/simulation/versus_results.cpp \
  tests/championship/pickups_test.cpp \
  -o /tmp/mcr_championship_pickups_test
/tmp/mcr_championship_pickups_test
```

Result: `championship-pickups: all checks passed`.

## Driven Championship observation

```sh
python3 -m analysis.qa_harness.championship_capture check easy --drive
```

The original launched course 0 from Single Player New, with one human,
seven CPUs and seed 10000. Fixed keys came from the stock-model pilot.
Runs `20261213T131929Z-3865835` and `20261213T132733Z-3875299` both
show the event counter at `+0x980` changing on participant 7 at tick
776. This is the only such change in the interval. No vehicle pose or
object placement writes were used.

The `mcr.championship-grid.v3` strict repeat and live projection pass
through tick 1800. Ordered object snapshots match on 1801 samples,
including slot ownership. The 1803 × 232 equipment/event fields match
exactly. Controller checks cover 1802 publications including initialization.
The largest absolute difference across 80 motion/progress fields was
4.440892098500626e-16 on P5 VY. The full sequence uses the shared
`cpu_comparison.compare_objects` policy. These results establish one
same-seed repeat with a positive event, not a full-season reconciliation.

## Full-race collections

The [Medium pair](MCR-15-ACCOUNTING.md#single-player-medium) observes
the slot table through all of race one and the opening 481 samples of
race two. The original and native journals match on 39 slot records
including the initial kind, lifetime, XYZ binary32 bits and releases.
Course 0 started with six money and four repair objects. Each released
slot disappeared for the rest of the race. A change in the collecting
driver's +0x980 (money) or +0x990 (repair) identifies the recipient.
If two objects of the same kind disappear simultaneously, the reader
reports the set of slots and the recipient multiset. It cannot infer
their individual pairing from counters alone.

| Tick | Slot | Kind | Participant | Original sound |
| ---: | ---: | --- | ---: | ---: |
| 806 | 7 | Repair | 5 | 420 |
| 891 | 5 | Money | 1 | 418 |
| 1255 | 4 | Money | 4 | 418 |
| 1317 | 9 | Repair | 5 | 420 |
| 1501 | 0 | Money | 3 | 418 |
| 1781 | 3 | Money | 4 | 418 |
| 2284 | 1 | Money | 5 | 418 |
| 2488 | 2 | Money | 3 | 418 |
| 2767 | 6 | Repair | 3 | 420 |
| 5229 | 8 | Repair | 2 | 420 |

For both original runs, RVA `0xfcd0` requests the positional sound at
VA `0x4100f5`. Both keys and all ten ticks matched the native desktop
log. No driver balance changed between the launch and unsettled snapshots.
For example, driver 4 gained 200 credits from these pickups, 150 from one
credited destruction and 800 for placement. Its initial 950 became 2100.
Driver 5 received 100 for one pickup and 600 for placement, then spent
1000 before race two. The repair contacts contributed no credits. These
observations bound net changes at the snapshots. A transient write and
reversal between them would need a separate probe.

In the [four-player Hard pair](MCR-15-ACCOUNTING.md#four-player-hard),
human P1 collects slot 2 at tick 481. P2 collects slot 1 at 2078 after
repair contacts at 1250 and 1777. Each receives exactly 100 in extras.
CPU P5 collects three money objects and P7 collects one. All six money
slots were released, as were three of four repair slots.

## Repeated courses within one league

In the [Easy promotion run](MCR-15-PROGRESSION.md#uninterrupted-single-player-league)
the first and second visits to DAT 0–4 had the same number of money
objects (6, 11, 6, 10, 9) and repair objects (4, 7, 4, 7, 6).
For each course and each kind the two sets of initial XYZ triples
had **zero coordinates in common** when compared as whole triples.
For example, the first money slot on DAT 0 moved from approximately
(−4.783110, −0.025479, 0) to (−0.157375, −1.125201, 0).

The original and native traces agreed on each slot change, including
52 money and 37 repair releases over ten races. No new pickup appeared
after tick zero within a race. P0 took 15 money objects and the CPUs
took 37. No group included simultaneous releases of the same kind.
This result rules out a fixed list of money positions for these courses.
The count was stable across the visits.

## Second seed on the same Single Player route

The Easy seed-20000 holdout used the same roster size and stock human
car as the seed-10000 pair. Original runs `20261213T202416Z-99770` and
`20261213T202714Z-104682` used the input digest
`9be8b448c99a40ddb1803070c727f7809b497dbf5cf2e7f07819d6dbc711c2aa`.
Both compared to native SHA-256
`44a9453796878986cfa30f09c0c4e67498cdce11ca8973df54aae88a1c64e974`.
The strict original repeat and all 11,726 updates in
`mcr.circuit-ledger.v1` passed, with maximum absolute motion error
2.84218e−14 under the existing 1e−6 limit. The full RNG channel
contained 30,350 draws, including 377 gameplay draws.

The first race again started with six money and four repair slots.
At seed 10000, row 7 collected money slot 3 at tick 776. At seed
20000, row 0 collected that slot at 459, then repair slots 7 and 6
at 683 and 787. Five money and four repair slots were consumed by
the end of that race. The next race started with eleven money and
seven repair objects. At tick 469, row 5 collected money slot 4.
The native reader agreed on object records, recipients, settlements
and the second launch. Reproduce with the [seed control](../../docs/QA-HARNESS.md#championship-race-ledgers).

## Prepared money contention

REA/Ghidra batch
`ev_6cdce2429ed1acf580416a8d7b851f56f10cd05bcf3b159cea0e0e1093055d3f`
located the candidate loop, hit test and dispatcher. The instructions
below and the [prepared x86 check](../qa_harness/championship_pickups.py)
use the canonical EXE identified above. VAs use base 0x400000.

- RVA 0xf900, called at 0x4204ec, scans participant rows in increasing
  order. At 0x40fa2b–0x40fa42 it increments EBX, adds 0xbb8 to the car
  offset and compares the row against the signed count at +0x57b4.
  Each row rebuilds its candidates. At 0x40f9ab the signed negative
  lifetime test drops objects consumed earlier in this update.
- RVA 0xcf60 at 0x40cf60–0x40cf6e skips a zero active byte at +0x795.
  At 0x40cfba–0x40cfdf the projected height uses the inclusive
  binary32 bounds at 0x45c548 and 0x45c544. At 0x40d160–0x40d169 the
  horizontal distance test excludes equality.
- On contact, 0x40fa12 calls RVA 0xfcd0. Kind 20 calls RVA 0xeb50
  with event 0 at 0x40fe1b. The circuit lane (+0xaec = −1) updates
  count and combo and resets the timer to 180 with +0x8b8 = 120.
  Then 0x40fe20 writes lifetime −1. The signed decrement and unlink
  at 0x40fa62–0x40fa80 leave lifetime −2 with an empty list head.

The probe constructs one definition-5 object at the origin in bucket 32,
eight upright cars at its center and a full sound queue. It runs the
whole update with no substituted contact routine. A read-only hook
observes the request for cue 418 before the queue-full return. This
checks the request, without playing a sound. Compare against the normal
native pickup and event helpers with the authorized interpreter.

```sh
cmake --build --preset core --target mcr_championship_pickups_tests
analysis/raw/qa-harness/oracle-v1/env/bin/python -m analysis.qa_harness.championship_pickups \
  build/core/mcr_championship_pickups_tests
```

All 256 active masks matched for the survivor count, event total and
each driver's count, combo and timer. The lowest active row received
the only event. With no active row the object remained linked and
its lifetime decreased from 100 to 99. At each of ±0.02, the exact
binary32 boundary and the adjacent value toward zero allowed contact.
The adjacent value away from zero missed. All six comparisons matched.
These controls establish the order given co-located rows. A race with
separating vehicle contacts may never produce that geometry.

## Four local drivers at contact and expiry

The four-player Easy pair `20261213T225406Z-399052` and
`20261213T230123Z-414639` uses seed 10000 and the same keys as the
first ledger. Row indices below are zero-based. The observer checks
the field before and on each event. The desktop comparison includes
the frame immediately before and after each tick as well as the tick
itself. It also samples the middle of the money animation at tick 906.

| Row | Tick | Exact ledger transition |
| --- | ---: | --- |
| 2 | 816 | Money timer −818 to 180 |
| 2 | 996 | Money timer 1 to 0 |
| 1 | 1278 | Repair timer −1280 to 180 |
| 1 | 1458 | Repair timer 1 to 0 |
| 1 | 2432 | Money count 1 to 2 |

All 39 full RGB565 frame comparisons passed after the
[destruction corrections](MCR-15-VIEWS.md#four-player-destruction-and-attached-effects).
The comparisons include the visible pickup sprites and each local HUD
without a mask. They establish the displayed pixels in those views.
The placement and award checks establish the underlying object and
recipient independently.

## Two cars reach the same cash pickup

**Observed in an input-only race.** A native search of Easy opening
seeds 10001–10041 found a candidate on course 0 at seed 10041. Freeze
the keyboard script before launching the original. Its SHA-256 is
`6cac3afc116ca72c857d9a55bdf419dd233feabfcac723dc49a05e0f54bffceb`.
The first headless attempt (`20261214T030237Z-838042`) clicked during
the shop transition and never reached a race. It is invalid. The two
fresh observations used eight seconds between menu actions.

Original runs `20261214T030718Z-845934` and `20261214T031516Z-861557`
each recorded one human in row 0 and seven CPUs. Slot 0 contained
definition 5 at (−0.1527791023, −0.8884084821, 0). Its only release
through tick 480 was on that tick. The human's cash count rose from
0 to 1 and the timer changed from −482 to 180. Row 1 stayed at zero
and its timer fell from −482 to −483. The human's timer reached zero
at tick 660. These are actual slot and account changes. No position,
timer or recipient was written by the observer.

The strict repeat and native `mcr.circuit-ledger.v1` comparison passed
11,650 updates × 328 fields through the first finish at tick 11168
and the second opening at tick 480, including 414 gameplay RNG draws.
The first bit difference was row 0 velocity X at tick 360
(8.43 × 10⁻²³). The maximum absolute difference was row 5 velocity X
at tick 6229 (4.44 × 10⁻¹⁶, tolerance 10⁻⁶). All discrete fields and
pickup coordinate bits matched. The original stores images by tick
only. The second launch replaces images through tick 480. The first
race's ledger and car blocks survive both launches.

**Desktop replay.** Native SHA-256
`696c5af80af1957b7d329612064db760919c2d1b720267d0a32ba459ea1f4afe`
kept one XID. All 14 RGB565 race images matched both recordings, including
the first race at ticks 481, 659, 660 and 661 and the second at 0, 360,
479 and 480. This does not supply a first-race image of contact at 480.
The 11,650 cosmetic states and the two sequences of 178 and 13 sound
requests agreed. The Results and Rating table crops, account totals and
driver name had zero differences. Before phase registration the full
panels differed from the primary at 172, 192 and 825 pixels respectively,
including 682 in the next-race preview. All 682 are explained by the
[registered A2 frames](MCR-15-VIEWS.md#next-course-preview).

**Prepared replay of the recorded geometry.** The paired ledger proves
who received the pickup. To check who else could reach it,
`championship_pickups.recorded_geometry` copies the eight post-update
poses at 479 and 480 from the first opening. It uses position at
`+0x6f8`, forward at `+0x750`, cached up at `+0x798`, contact bounds
at `+0x7d0`, radius and aspect at `+0x7e0`, and four corners starting
at `+0x8c4`. The original reads the broad-phase bounds via
`0x40f92c → 0x4083f0` and the contact basis at
`0x40cf78..0x40d169`. The replay links a fresh object at the recorded
coordinates in a prepared world, resets event 0 and varies the active
mask. It compares the pinned `0x40f900` update with native collection.
The actual dispatcher skips an object after its first consumption,
so a second successful dispatch would be a defect.

| Active rows | Tick 479 | Tick 480 |
| --- | --- | --- |
| None, or only rows 2–7 | No award | No award |
| Row 0 alone, or everyone except row 1 | No award | Row 0 |
| Row 1 alone, or everyone except row 0 | No award | Row 1 |
| Rows 0 and 1, or all eight | No award | Row 0 |

All 28 variants matched, including each of rows 2–7 in isolation.
This identifies two eligible cars at the sampled pose. The prepared
variants do not change the races used for settlement. See the
[paired commands](../../docs/QA-HARNESS.md#championship-race-ledgers).

**Other courses.** A separate native diagnostic kept checking the
remaining cars after the first successful contact, without dispatching
again. The same 80-race input journals produced 835, 824 and 820 money
collections in the solo win, two-seat win and two-seat loss. Three
additional pairs of eligible cars appeared, all in the solo route.
The original solo ledger recorded exactly one collection for each.

| Race | Tick | Slot | Original recipient | Later eligible row in the native diagnostic |
| ---: | ---: | ---: | ---: | ---: |
| 14 | 8351 | 3 | 4 | 6 |
| 23 | 11722 | 0 | 2 | 6 |
| 49 | 449 | 7 | 0 | 1 |

Eligibility of the later row is a native inference. The original
stops scanning the slot on consumption.

## Limits

- Three starting seeds do not exhaust the placement generator.
- The checks cover the sampled timer boundaries and contact geometry.
- Other courses, viewpoints and unsampled animation ticks need their own
  image comparisons.
