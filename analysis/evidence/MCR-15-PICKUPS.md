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

- Investigation date: 2026-12-13.
- Canonical reference recorded by MCR-14: `AsphaltDuell.exe`, SHA-256
  `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- Original evidence reused here is the pinned x86 and bounded Versus capture
  evidence already documented in [MCR-14-CPU](MCR-14-CPU.md) and
  [MCR-14-RESULTS](MCR-14-RESULTS.md). No new original runtime trace was
  collected for this note.
- Native evidence: the asset-free test
  `tests/championship/pickups_test.cpp`, compiled standalone as shown below.
- Scope is the existing shared circuit/Versus pickup path. It does not establish
  that Championship invokes the same object builder or award path.

## Original executable evidence reused from MCR-14

**Observed statically** in `FUN_00421920` and its setup caller: initial object
placement is skipped only for Time Trial (`0x4200b9`). The table at
`0x42194e..0x421b40` includes definition 5 at density `0.15f` and definition 9
at `0.10f`; the mode branch at `0x421b2a..0x421b40` selects this table outside
state 2. The setup loop truncates face-area sum times density, samples candidates
with four random words per attempt, and rejects positions near participants or
earlier objects (`0x421b53..0x421d48`, `0x421caa..0x421d13`). The density and
rejection behavior are from MCR-14's static instruction trace; the exact
Championship call path, object coordinates across independent seeds, and
repeat-race stability remain open.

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
from MCR-14. Whether Championship settles collected track money through this
same row builder is not established here.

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

## C3 gaps left open

- Other seeds, leagues, roster sizes, race re-entry and restored campaigns
  still need independent object comparisons.
- **Contention and clocks:** no original trace isolates two participants
  reaching one pickup on the same update, the winning slot/iteration order,
  event-clock boundaries in a Championship race, or return/respawn behavior.
- **Economy ledger:** award helper arithmetic is covered, but no original
  Championship pickup-only race reconciles starting balance, live pickup
  deltas, race award, league totals and next-race purchasing power for human
  and CPU rows.
- **Presentation:** no Championship capture verifies object animation,
  disappearance, cue, HUD money feedback, or matching pickup phase.
