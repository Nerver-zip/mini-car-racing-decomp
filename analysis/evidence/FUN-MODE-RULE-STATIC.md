---
title: "Fun mode rule dispatch and state: initial static evidence"
summary: "Instruction-level reconstruction of Fun dispatch, limits, scoring, flags, and native interaction coverage, with original-runtime gaps classified."
category: evidence
status: current
tags:
  - gameplay
  - multiplayer
  - evidence
---

# Fun mode rule dispatch and state: initial static evidence

## Provenance and scope

Instructions were inspected with `objdump -d -M intel` on the canonical
`AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Addresses below are **VAs** (image base `0x400000`); subtract that base to get
RVAs. This is static evidence, not a runtime trace. The existing frontend
observations associate selection values 7, 8 and 9 with Deathmatch, Capture
and Keep, respectively; verify the full call path at runtime before treating
that association as direct observation of the simulation state.

## Dispatch and shared state

- At `0x41aec8..0x41aeec` the dispatcher indexes a nine-entry jump table.
  Entries 7, 8 and 9 lead to `0x41af29`, `0x41af3a` and `0x41af4f`, which
  write 0, 1 and 2 respectively to the same session-descriptor field and call
  `0x4229f0` at `0x41af69`. At `0x422a1c..0x422a22` the descriptor field
  `+0x368` is copied to coordinator `+0x4143c`. This establishes three
  distinct branches sharing an initializer; it does not establish complete
  mode rules.
- `0x422cce..0x422d12` copies descriptor `+0x36c` to `+0x41438`,
  multiplying it by 10 only for variant 2, and initializes every vehicle via
  `0x40ecf0`. That routine stores the variant at vehicle `+0xaec`, the
  supplied limit at `+0xaf0`, and zeroes vehicle `+0xaf4`. The latter is the
  score field: it is incremented by `0x40eb50` under mode-dependent event
  branches and compared to the score limit by `0x421447..0x421458`.
- Descriptor `+0x374` is multiplied by 7200 at `0x422d2f..0x422d45` when
  positive and stored at coordinator `+0x414b8`; otherwise it becomes zero.
  Interpreting this as minutes times 120 Hz is supported by the established
  race update cadence but the precise start/expiry tick needs runtime checking.
- In the score-limited Fun branch `0x42142b..0x4214a1`, a vehicle score
  **equal** to `+0x41438` sets coordinator `+0x41058` to the participant count
  and marks all participants finished. The timed branch at
  `0x4214b4..0x4214dd` similarly marks them finished after a separate countdown
  becomes negative. Outcome classification and tie handling are unresolved.

## Deathmatch (variant 0)

- `0x40ebf6..0x40ec05` increments vehicle score `+0xaf4` for event 1 only.
  At `0x420512..0x4205d7`, the newly destroyed vehicle path obtains a candidate
  attribution index from vehicle `+0xa0c`, checks it is nonnegative and that
  other vehicle state predicates pass, excludes attribution to the victim
  itself, and emits event 1 on the attributed vehicle. This supports credited
  destruction as a scoring pathway, not scoring every collision. The precise
  attribution writer, its lifetime and all eligibility predicates require
  further examination.
- `0x40d40c..0x40d432` clears vehicle `+0x9ec` on destruction and, only if it
  had been nonzero, decrements score in variant 0 with a floor of zero. Do not
  label this condition a suicide or assume all deaths penalize the victim
  until its writer and calling context are established.

## Flag modes (variants 1 and 2)

- For either nonzero variant, setup calls `0x423060` at `0x422d61..0x422d75`
  and initializes coordinator `+0x41440` to -1 at `0x422dbf`. The former
  chooses a random world candidate through `0x44d500`, tries up to 20 candidates
  against participant proximity via `0x40d7c0`, saves XYZ at `+0x41444`, and
  creates an object via `0x40f630` with type 11. The candidate count and table
  come from course state `+0x8434/+0x8438`. Thus a fixed guessed spawn per map
  would not follow this path. The exact candidate format and object pickup
  geometry requires runtime validation.
- For variant 1, setup scans 60-byte world records at `+0x8358` for the first
  whose byte `+0x26` equals 2 and saves the pointer in `+0x41454`
  (`0x422d8b..0x422db9`). During an active held-object state,
  `0x420893..0x420918` applies geometric test `0x40edc0` to that record and
  the carrier; on success, emits event 3, creates a fresh object via
  `0x423060`, and clears carrier `+0x41440`. `0x40ec58..0x40ec61` increments
  the score for event 3. This supports a shared target geometry, not an assumed
  two-team/two-flag mechanism. Runtime validation of pickup and target crossing
  direction is needed.
- Coordinator `+0x40fec >= 0` copies a new index to `+0x41440` at
  `0x4207ae..0x4207ee`; see the pickup analysis below for its writer. For variant 2, the same path emits event 3 immediately and
  sets `+0x41458` to 240 if `+0x41058 != participant_count`
  (`0x4207f6..0x420820`). While a carrier exists, the counter decrements;
  whenever it becomes negative, event 3 is emitted and it is reset to 240
  (`0x42091b..0x420983`). `0x40ec80..0x40ec89` increments score for event 3.
  Thus the counter corresponds to 241 executions between subsequent points,
  subject to the finished-participant guard and exact call cadence.
- Carrier location is refreshed by `0x40ed70` only while the vehicle active
  field `+0x795` is set and vehicle `+0xb64` is nonnegative. The object-system
  byte `+0x3b708` triggers replacement and clears carrier at
  `0x4209b9..0x4209d4`; see the destruction analysis below for a writer.
  Other loss conditions and carrier-to-carrier transfer remain unverified.

## Next targeted investigations

Check the world candidate table and type-2 geometry against decoded course records.
Use bounded original runs to test flag pickup, crossing the capture target,
carrier destruction and Keep scoring cadence. Inspect result handling for
zero scores and ties and verify countdown start/expiry. Until then, this note
must not be used as proof of full original/native equivalence.

## Further pickup and destruction analysis

The initializer `0x40f060` maps object index 11 to interaction type 23.
`0x40f900..0x40fa12` tests objects against each vehicle with `0x40cf60`,
which first requires vehicle `+0x795` to be active. Accepted contact calls
`0x40fcd0`; tables `0x410134/0x410104` dispatch type 23 to `0x410083`.
That branch deactivates the object, copies its position and publishes the
contacting vehicle index to manager `+0x58e0` (coordinator `+0x40fec`).
No team or second-participant gate appears in that branch. This statically
supports pickup by one active solo vehicle, subject to the exact geometric
test and runtime verification; it resolves the writer noted as unknown above.

The carrier effect is created with flags 5 at `0x420826..0x420865`.
`0x4079da..0x407a0c` tests bit 4, a valid referenced vehicle, and the vehicle
active field `+0x795 == 0`, then sets coordinator byte `+0x3b708`. The
coordinator clears the carrier and requests a randomly selected replacement
location. This statically supports replacement after carrier destruction,
rather than assuming a drop at the death position. Runtime ordering, other
ways to lose possession and any carrier-to-carrier transfer remain unverified.

## Native integration leads

The type-2 target record is already decoded by
`AsphaltDuellCoursePayloadView::checkpoint_segment`: `p0`, `p1`, and `kind`
map to the geometry and byte inspected by the original. The existing
`TimeTrialSession::update_probes` and `test_checkpoint_crossings` reconstruct
vehicle bumper trajectories and two-dimensional segment intersection;
`0x40edc0` accepts both intersection parameters in `[0, 1]` and does not test a
crossing direction. Sharing this calculation would avoid reimplementing it in a
mode branch. The car must already be carrying the objective before that test.

The objective candidate list is generated rather than directly stored. At
`0x44d300..0x44d4f6`, the original visits 64 by 64 points in row-major order,
with each coordinate `-E + index * E / 32` (`E` is world half extent), queries
spatially indexed faces, checks face inclusion and wall-edge clearance, and
stores the accepted face index and two grid coordinates. `0x44d500..0x44d5ac`
reconstructs XY, uses `0x44d5b0` for the face-plane height, and returns the
signed face layer. `CourseCollisionWorld::vertices`, `faces`, and
`collect_faces` expose useful existing data; its bilinear heightfield sampler
is not necessarily equivalent to the face-plane height. Exact edge clearance,
face inclusion, RNG order, and the 20-attempt vehicle-distance test should be
validated before claiming candidate or spawn equivalence. Useful tests include
an inclined face, boundary edges and adjacent faces, fixed RNG, crossing in
both directions, a parallel or out-of-segment pass, inactive carrier, and
carrier destruction followed by replacement.

## Limit selection, countdown and standings

At `0x41ad1e..0x41ad55`, both limit fields of the Fun descriptor start at
zero. With frontend selector `+0x3038 == 0`, its value `+0x303c` is placed in
score field `+0x36c`; with nonzero selector it is instead placed in minutes
field `+0x374`. The frontend slider uses 1 through 100 for the selected limit
(see [Fun options evidence](FRONTEND-MULTIPLAYER-ROUTES.md#options-dialog-writes-and-slider-arithmetic)).
Thus zero in the unselected field means that limit is disabled; it is not a
selected zero-valued limit.

The loop initializes remaining time `+0x414bc` from configured duration
`+0x414b8` at `0x41f005..0x41f00c`. The race update calls the countdown
routine before testing whether to decrement time: at `0x421149` the countdown
sets `+0x41060` to zero when stage <= 2; `0x420bbf..0x420bd3` decrements the
remaining time only when the configured duration and `+0x41060` are nonzero.
The main loop increments `+0x41060` at `0x41f35c..0x41f372`. This supports
starting the time limit at the green stage rather than launch. The completion
check uses remaining time < 0, not <= 0; precise terminal tick and pausing
should still be compared against the running original.

The ranking path prepares negative score keys at `0x420739..0x420756` and
sorts them ascending at `0x420a06..0x420a49`, swapping on a strictly greater
key only. The timed completion path copies those positions to the final
participant positions even when scores are zero. Since non-adjacent swaps
can reorder equal keys, and no complete result dialog was observed, this does
not prove shared ranks, a tie declaration, or an arbitrary single winner. After
all participants finish, `0x42150f..0x421532` waits on `+0x41014` before
returning from the race loop; distinguish the finishing trigger from frontend
return. Further runtime evidence is needed for tie and result presentation.

## Pickup geometry and reusable native physics

`0x40f060` initializes the object-definition table from 32-byte rows; row 11
starts at stack `+0x1e4` before the copy at `0x40f4f4..0x40f504`. Its
interaction type is 23, radius field `+0x10` is the binary32 value 0.05
(`0x3d4ccccd`, written at `0x40f3f9`), and optional interaction field `+0x1c`
is zero (`0x40f40f`). The object collision pass `0x40f9d0..0x40f9f4` passes
these fields to `0x40cf60` for each active object/vehicle pair. The zero
optional field bypasses `0x40d095..0x40d12e`.

The function rejects an inactive vehicle at `0x40cf60..0x40cf6e`, then tests
the dot product of object-minus-vehicle XYZ with the vehicle up axis in
`[-0.02, +0.02]` (`0x40cf96..0x40cfdf`). It projects the XY offset onto the
vehicle forward and side axes, scales the forward component by car aspect
`+0x7e4`, transforms back, and accepts only when its squared magnitude is
strictly less than `(car radius + object radius)^2`
(`0x40cfe5..0x40d16e`). Existing native hazard collision code in
`step_original_vehicle` (`src/simulation/original_physics.cpp`) implements this
same transform and vertical guard; parameterizing or extracting it allows flag
pickup to share vehicle dimensions. The native helper and original flag
interaction still need a targeted runtime comparison; the threshold constants
and flag radius above are established by static instructions.

## Shared destruction and respawn path

`0x420512..0x420537` calls `0x40d380` on a destroyed active car; the latter
clears `+0x795` and initializes `+0x90c` from the 120 Hz update rate. The
common vehicle update `0x4084a7..0x4084d2` decrements that timer and invokes
`0x40ab00` at zero unless byte `+0xb0a` selects a different delay.

The Fun tick path does not call `0x40c9f0`, the ordinary checkpoint writer of
vehicle `+0xaf8`; this pointer starts as zero. With that pointer null and
`+0xb64 >= 0` (current contact face available), `0x40acd1..0x40acd7` keeps
XY and yaw, and `0x40ada4..0x40adca` adds 0.2 to Z. When contact face is
unavailable it uses the last face index `+0xb60`; `0x40acf9..0x40ad73`
selects each edge i with `neighbors[i] >= 0` and sums its endpoints
`vertices[i]` and `vertices[(i+1)%3]`. `0x40ad75..0x40ad9f` divides each
sum by two and the selected-edge count, without a visible zero-count guard.
A defensive native fallback for zero edges is therefore a documented deviation,
and the function and scene behavior remain unverified by a Fun runtime trace.


## Native implementation and interaction QA

Current native paths are:

- Frontend selections 7/8/9 create one-player sessions through
  src/app/native_frontend.cpp and src/app/native_race_viewer.cpp. The
  selector-to-world mapping is documented in
  FUN-TRACK-WORLD-MAPPING.md.
- FunModeSession owns the countdown, mode state and reset. FunModeScore models
  credited Deathmatch eliminations, the conditional penalty, Capture scoring,
  Keep pickup and periodic carrier ticks. FunModeLimit applies score and minute
  options and the recovered terminal comparisons.
- FunFlagWorld chooses the generated objective candidates, uses the shared
  original-object contact transform for pickup, tests the first kind-2 course
  segment for Capture, replaces a flag after its carrier becomes inactive, and
  tracks carrier state.
- FunVehicleLifecycle supplies the bounded 120-update death and respawn path.
  It uses the last valid course face where available and a documented initial
  pose fallback otherwise.
- The native HUD shows mode, score, configured limit or remaining time, carrier
  state, and the solo-practice combat boundary. The flag graphic uses DAT 357
  entry 111.

Focused tests cover countdown and reset, score events, score/minute limits,
candidate generation, face-plane contact, swept crossing, repeated Capture,
carrier loss, and Keep's immediate point plus one point every 241 carrier
updates.

The bounded native integration run is recorded under the ignored
analysis/raw/qa-harness/fun-modes-final directory. The normal matrix exercises
all 33 mode/world launches with one participant, checks resources 41–51,
observes movement and changing frames, then returns to the selector in the same
process. Separate all-world fixtures reposition the car to each actual selected
candidate; the existing contact and crossing functions decide scoring.
Capture reaches score 1 on all eleven worlds. Keep reaches at least score 2
after the periodic update on all eleven worlds; on some worlds the car can be
destroyed after scoring and the flag is replaced, so the fixture checks the
recorded score even when the carrier is subsequently lost. No fixture directly
injects a score event.

These are native implementation and regression results, not comparisons with
the original runtime. In bounded hash-pinned Wine run
`20261203T060048Z-900639`, the original one-player CTF route reached track 8
and the pre-input HUD showed `PTS: 0`. A controlled five-second Up input was
reported complete, but captures at 118 and 128 seconds were black. The run
therefore confirms session entry and initial HUD only; it did not observe a
score, timer, flag-position, pickup, capture-direction, or respawn transition.
Keep all relevant FUNCTION_MAP rows at PARTIALLY_IMPLEMENTED and fidelity NONE.
The next useful experiment is to sample coordinator carrier/position fields
`+0x41440/+0x41444`, participant score `+0xaf4`, and remaining timer `+0x414bc`
while capturing immediately around one controlled pickup and capture crossing.
See COMPARISON.md for the current evidence boundary.
