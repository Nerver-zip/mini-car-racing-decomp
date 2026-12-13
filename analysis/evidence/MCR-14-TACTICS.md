---
title: "MCR-14 CPU Tactics Static Trace and Course-0 Negative Control"
summary: "Static x86 trace of post-route tactics and nonzero-mode object-contact latch behavior, with course-0 coverage limits."
category: evidence
status: current
tags:
  - mcr-14
  - opponents
  - controller
  - tactics
---

# MCR-14 CPU tactics static trace and course-0 negative control

## Scope and reference

This note traces the two routines called after the main route calculation in
`FUN_00403870`. The reference is the pinned
`AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Static instruction addresses below are VAs from
`objdump -d -M intel --no-show-raw-insn`. Ghidra 12.2 pseudocode was used as
a navigation aid and checked against the instructions.

The runtime reference is the isolated, input-only Easy course-0 capture
`20261212T134908Z-2996336`, declared by
`analysis/raw/qa-harness/readiness/cpu-lap/plan.json` and bound by its
manifest. It records 4,002 CPU decision boundaries from initialization
through tick 4000, along with each controller's 0x23c-byte state before and
after the decision. It is one natural run, not evidence of general behavior.

## Call context

At coordinator `FUN_004201b0` call site `0x420250`, the controller refreshes
on initialization and every fourth update. `FUN_00403870` then calls the
route and steering routine `FUN_00403df0` at `0x403bdf`, followed by
`FUN_00404790` at `0x403c0a` and `FUN_004048d0` at `0x403c11`. The resulting
steering, throttle, and button word are sent to the ordinary vehicle latch
at `0x403ddd`. On held updates, `0x403870` takes its early path at
`0x40387c..0x4038a2` and reapplies the stored command without calling these
three routines. This places the tactics on the refresh path, before vehicle
motion, while the common latch still runs on held updates.

The command and controller recorders in the cited run show 1,002 refreshes,
3,000 held decisions, and zero gameplay RNG draws inside the decision
boundary. They record the decision-time values available to these two
routines. The target car read through the damage-cause index is not part of
the compact `RaceObservation` used by the current native replay boundary.

## `FUN_00404790` — rear equipment pulse

The nonzero check at `0x40479c..0x40479e` branches directly to the epilogue
at `0x4048c7`. Only the caller clears or increments `+0x200` at
`0x403d6b..0x403d9f`. V1 tick 796 refuted the initial interpretation
that this branch overwrites steering with `+0x230` (expected +1, obtained 0).
That override belongs to `0x4049fb` and the separate `+0x22c` timer.
When `+0x200` is zero the function only enters its pulse-arming
calculation when controller `+0x1a4` is clear, controller `+0x204` is
negative, and vehicle rear equipment ID `+0x958` is nonnegative
(`0x4047a4..0x4047ce`). The rear slot and charge fields are also identified
in the [equipment layout](MCR-13-EQUIPMENT-CAPACITY.md).

The pulse score uses the signed 32-bit product of
`(controller+0x1fc - car+0xacc) * car+0x964` at
`0x4047d4..0x4047f1`, converted to x87 and divided by controller `+0x1fc`.
It adds a term from controller `+0x208` and a deterministic fraction derived
from the car forward vector at `+0x750/+0x758` (`0x404807..0x404829`).
That fraction is produced by `FUN_00404af0(1)` through `FUN_00451f30`,
masked to 16 bits, and scaled by `1/65536` and `0.1` (`0x40481f..0x404845`,
`0x404a87..0x404ba3`). The function also records an intermediate at
controller `+0x234`.

When controller `+0x160` is nonnegative, the score is divided by
`(current route entry length + 2) / 3`; one third of absolute steering is then
added to that quotient (`0x40484d..0x404880`). If the score exceeds
`controller+0x13c + 1`,
`0x404899..0x4048c1` writes `1` to `+0x200`, stores another
deterministic fraction in `+0x208`, and sets `+0x204` from
signed division of `controller+0x1ac` by four with truncation toward zero
(`0x4048ac..0x4048c1`). The common caller tail may increment or clear
`+0x200`; the routine itself contains no button write.
`FUN_00403530` initializes several adjacent controller parameters from its
difficulty index at `+0x21c`, but does not initialize the `+0x13c` threshold
in that body. The source of that threshold is not resolved here.

**Observed in the course-0 run:** the CPU has rear ID `-1` for every sampled
decision. Controller `+0x200` stays zero and `+0x234` stays zero. The
rear-slot guard therefore prevents this capture from testing the pulse
calculation or the steering override. No inference about rear-equipment
tactics can be drawn from its full lap.

## `FUN_004048d0` — recent-hit steering and positive contact handling

The first path is a short steering override. While controller `+0x22c` is
positive, the function writes `+0x230` to steering `+0x164` and decrements
the timer (`0x4048d7..0x4048e1`). Otherwise it reads the vehicle's last
damage-cause index at `car+0xa0c`, resolves that driver's 3000-byte record
from controller `+0x14c`, rejects self-targeting, and requires controller
byte `+0x140` to be set (`0x4048e5..0x40491e`).

For an eligible target, the routine requires squared planar distance below
one quarter of `controller+0x12c` squared (`0x404924..0x40496f`). It then
tests the target's forward-vector dot product against the victim's
`+0x7cc` value and bounds the absolute planar cross product by
`controller+0x174 * 0.35` (`0x404975..0x4049c3`). On success it stores a
left/right command of `-1` or `+1` at `+0x230` based on the cross-product
sign, then arms `+0x22c` from signed byte `+0x140` (`0x4049c5..0x4049f3`).
The target driver's pose and forward vector are therefore decision inputs
that the compact course-0 `RaceObservation` does not expose.

The second path handles a latched nonzero-mode object contact. Vehicle byte
`+0xa39` must be set and controller byte `+0x141` must be set
(`0x404a14..0x404a30`). The latch writer is `FUN_0040cf60` (`0x40cf60`),
whose mode argument is tested at `0x40cff7`. After the vertical contact gate,
its nonzero-mode block runs before the final summed-radius comparison
(`0x40d08f..0x40d12e`). It requires raw forward offset to be strictly positive
and strictly less than car field `+0x7d0 * 5.0`, absolute lateral offset to
be strictly less than `2 * +0x7d8`, and the sign-extended owner byte to differ
from car `+0xaa4` (`0x40d095..0x40d0eb`). If `+0xa39` is already set, it only
replaces the record when the old normalized `+0xa40` is greater than the new
raw forward offset (`0x40d0ed..0x40d106`). A write sets `+0xa39`, preserves the
mode in `+0xa44`, and stores lateral and forward offsets normalized by
`+0x7d8` and `+0x7d0` into `+0xa3c/+0xa40` (`0x40d108..0x40d12e`). The x87
path spills coordinate differences, basis components, and final offsets to
binary32 locals before these comparisons and stores. In particular,
`0x40d0aa..0x40d0b6` multiplies `+0x7d0` by the float at `0x45c384`, whose
little-endian bytes are `00 00 a0 40` (`5.0f`); it does not use `0.05f`. The
vehicle's QWORD position is first rounded to DWORD locals, and the vertical
gate reads the transformed up vector at `+0x798`. `FUN_0040c850` writes that
vector from the local +Z basis at the `0x409537` call before the booster loop.

At the vehicle booster caller `0x408542..0x408561`, record type 3 supplies
mode `-1` and type 4 supplies mode `+1`; the owner is `-1`. The shared object
pass caller at `0x40f9d0..0x40f9f4` instead passes the dispatch row's `+0x1c`
mode and the node's signed owner byte. In the initialized table, definition 5
(Versus event zero), definition 9 (Armor Up), definition 10 (Ammo Up), and
definition 11 (flag) have mode 0; rear definitions 0–4, course definitions
6–8, and definition 12 have mode 1. The rows are keyed by dispatch value and
radius at `0x40f124..0x40f202` for definition 5, `0x40f351..0x40f40f` for
definitions 9–11, and `0x40f416..0x40f448` for definition 12. This mapping is
static and its contact effects were not independently captured for this
branch.

For a latched contact, the controller checks normalized forward offset
`+0xa40 < 1`, extra equipment ID `+0x970 == 0`, remaining charge `+0x978 > 0`,
`abs(+0xa40) < 0.7`, and contact mode `+0xa44 > 0`
(`0x404a36..0x404a7f`). Extra ID 0 is Jumpjets per the
[special activation evidence](MCR-13-SPECIAL-ACTIVATION.md#42-jumpjets-0x970--0-garage-cell-2-in-the-cli-order-special-n--3).
It then calls `FUN_00404af0(1)` and sets button bit 8 when the returned
deterministic fraction exceeds `0.5` (`0x404a81..0x404a97`). Regardless of
that selection, the routine clears contact latch `+0xa39`. If bit 8 is not
set, it steers to `+1` for negative side offset `+0xa3c`, otherwise `-1`
(`0x404a9d..0x404ae9`). This is a static branch description; the course-0
runtime sample does not reach the latch or controller response and serves only
as a negative control for these paths.

**Observed in the course-0 run:** controller `+0x140` is zero and
`+0x141` is one throughout. Vehicle `+0xa39` stays zero, and controller
`+0x22c/+0x230` stay zero. The run contains 88 ordered pair-damage requests
and vehicle `+0xa0c` changes to driver 0 at tick 404, but the target-response
branch is disabled by `+0x140`. No positive-mode contact latch occurred.
This is a useful negative control for contact without a controller reaction.

## Native static reconstruction and boundary requirements

The native `CpuDriver` models both routines on the refresh path, and mutable
contact callers publish the original latch fields. The booster caller passes
its `-1/+1` mode; the Fun object pass supplies each dispatch row's mode and
owner, while legacy course hazards use mode `+1`, owner `-1`. The implementation
follows the instruction ranges above, including the wrapped
32-bit multiply at `0x4047e4..0x4047ed`, the 16-bit deterministic fraction
from `FUN_00404af0(1)` and `__ftol`, the signed low/high bytes of profile
`+0x140`, the strict distance/dot/cross tests, the one-refresh `+0x22c`
steering override, and the positive contact latch/Jumpjets branch. The
`+0x200/+0x204` common-tail updates from `0x403d61..0x403dc1` are modeled too.
The helper called by these paths reads only the forward vector; synthetic
regressions confirm it does not add a gameplay RNG request.

The public observation boundary retains offset-based names, and
`RaceDrivers::observe_cpu` now maps the live inputs. It supplies route length
for course `+0x3f68`, route count and the 60-byte route records for
`+0x3f50/+0x3e98`, route remaining for vehicle `+0xacc`, rear inventory for
`+0x964`, and rear ID for `+0x958`. It also supplies the `+0xa38` action
acknowledgement, `+0xad3` finish/control lock, extra ID/charges `+0x970/+0x978`,
and contact latch `+0xa39/+0xa3c/+0xa40/+0xa44`. The low 14 bits used by the
setup helper come from the inferred canonical coordinator row address
`0x2614 + 0xbb8 * participant`; this is a layout constant, not a native
allocation address. `controller_field_208_initial` is only the fallback when
route records are absent; the normal RaceDrivers path initializes it from
those records. For hit avoidance, `CpuVehicle` derives the target forward
vector and damage source `+0xa0c` from `OriginalVehicleState`, and uses the
exact model `+0x7cc` field preserved by `original_model_contact_anchors`.
Reconstructing this value from a local point and center offset can lose one
binary32 bit. The Easy course-0 negative
control still has rear ID `-1` and controller response byte `+0x140` clear, so
its rear and hit branches remain closed despite these inputs being mapped.

**Synthetic static regression:**
`tests/versus/cpu_driver_test.cpp` covers the rear score gate and pulse, the strict
recent-hit lateral predicate and delayed steering override, positive-contact
Jumpjets selection and fallback steering, contact consumption, byte `+0x141`
disablement, combined front/special button bits, and inert Easy course-0
defaults. `tests/simulation/original_object_contact_test.cpp` covers independent latch
window writes, normalized offsets, the strict `+7d0 * 5.0f` and side
boundaries, signed-byte owner exclusion, DWORD-rounded vehicle position,
retention, and the read-only const overload. Reproduction,
using scratch binaries outside the shared CMake build:

```sh
mkdir -p /tmp/mcr14-tactics
c++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -Iinclude \
  src/formats/asphalt_duell_course.cpp \
  src/simulation/cpu_parameters.cpp \
  src/simulation/opponent_course_navigation.cpp \
  src/simulation/cpu_driver.cpp tests/versus/cpu_driver_test.cpp \
  -o /tmp/mcr14-tactics/cpu-driver-test
/tmp/mcr14-tactics/cpu-driver-test
c++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -Iinclude \
  src/simulation/original_object_contact.cpp tests/simulation/original_object_contact_test.cpp \
  -o /tmp/mcr14-tactics/object-contact-test
/tmp/mcr14-tactics/object-contact-test
```

These verify synthetic branch mechanics only. They do not compare the
previously unreached 4790/48d0 paths or the contact latch against an Original
decision trace, and do not establish bit-exact score behavior for runtime
`+0x208` initialization or the unmapped car/course values. Do not call the
functions behaviorally matched on this basis.

The ignored C4 prepared diagnostic `analysis/raw/mcr14/r26prep-c4.json`
records the first Original latch at tick 1153, native `+0xa39` missing at tick
1154, and a native-input steering mismatch at tick 1156. The later
`analysis/raw/mcr14/r29-c4-offline.json` still shows that latch miss after the
up-vector correction. The instruction constant at `0x45c384` exposed the
remaining scale error (`5.0f` had been modeled as `0.05f`). These prepared
reports are diagnostic artifacts, not certification or evidence of general
compatibility; no compatibility claim is based on them.

## Initial decision-boundary checklist

The original investigation called for original decision and car-state
snapshots that reach each guard. Keep every private trace under ignored
`analysis/raw/` paths.

1. For the `0x4790` path, use a legal CPU setup with a rear item and positive
   rear charge. Record controller state, rear ID/charge, route scalar fields,
   difficulty, refreshed steering before and after the call, and the exact
   first tick when `+0x200/+0x204/+0x208/+0x230` change. Repeat with an empty
   rear slot as a negative control.
2. For recent-hit steering, capture a damage-causing opponent with
   `controller+0x140` enabled. Record both cars' decision-time position,
   forward vector, `+0x7cc`, the victim cause field, controller thresholds,
   and the first steering/timer change. Include controls just outside the
   distance and cross-product predicates.
3. For positive-mode contact handling, capture a course with type-4 records
   and a CPU with Jumpjets. Record the contact latch fields before and after
   `0x48d0`, Jumpjet ID and charge, button word, deterministic helper input,
   and the next vehicle update. Include type-3 contact, no-charge, and
   out-of-vertical-window controls.
4. Compare each decision on the original observation stream, then on native
   observations. The present trace demonstrates zero game-RNG draws in this
   single Easy course-0 sample. The synthetic fraction path is deterministic;
   confirm original draw counts at new branches before relying on that result
   more broadly.

The capture does not establish whether all Fun modes run these routines,
which legal difficulty levels change the relevant controller fields, or
whether every Versus CPU has both controller bytes enabled. See the [mode contract](MCR-14-MODES.md) for normal Fun eligibility
and the [expanded matrix](MCR-14-CPU.md#expanded-parity-matrix) for V7
and V9. Those runs exercise contact and rear acknowledgements on both
observation streams. They leave isolated score intermediates and the
positive Jumpjet guard open.
