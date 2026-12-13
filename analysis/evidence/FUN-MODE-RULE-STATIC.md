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

## Prepared flag contact and destruction in the same update

On the canonical executable hash above, `FUN_004201b0` (RVA `0x201b0`)
updates projectiles at VA `0x4204e1`, calls object contacts at `0x4204ec`,
and handles vehicle destruction at `0x420537`. It publishes the contact at
`0x4207ae..0x4207ee`, awards the Keep pickup at `0x4207f6..0x420820`,
updates the Keep counter at `0x420924..0x420983`, and handles carrier loss
at `0x4209b9..0x4209d4`. This order is instruction evidence, not proof of
all interaction ordering inside the object pass.

In isolated original run `20261205T213428Z-635142`, the research shim moved
car 0 to the generated objective and set its health to -1 and source to 0 at
tick 500. The original performed the actual contact and destruction. After
that update, lifecycle telemetry recorded carrier 0, score 1, counter 239,
health -1 and inactive car; after tick 501 it recorded no carrier, score 1
and counter 238. The lifecycle trace SHA-256 is
`891d9951e1f55ff1e14d616a07ba05aa7bf657bf1cbf3978c787fe5a97845079`;
the Fun state trace is
`0ca95bebec94defd42b2dc765488b340a9d99ba7a1ae890fbae6f40c4a9bf2d5`.
Configuration: `MODE=batch`, `FUN_TRACE=1`, `FUN_LIFECYCLE_TRACE=1`,
`FUN_PREPARE_PICKUP=1`, `FUN_PREPARE_FATAL_FLAG_CONTACT=1`,
`ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=650`, `MAX_TOTAL_STEPS=3000`,
`EXIT_ON_DONE=1`; the existing isolated runner used a synthetic profile and
the Keep selection. This is a prepared state, not a natural projectile hit.

Native `FunFlagWorld::stage_update` now records the ground contact before
vehicle destruction and publishes the acquisition afterwards; carrier loss
updates the Keep counter first. The prepared native fixture checks the same
carrier/score/counter/active sequence:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode keep --fatal-flag-fixture --track-count 1
```

A unit fixture also exercises loss with a zero counter, based on the static
instruction order; that boundary has no original runtime capture. Natural
fatal collisions, other vehicles and modes, detailed geometry and ordering
between other contact types remain unverified.

## Front-weapon status strip

For canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0043dc50` (RVA `0x3dc50`) reads the front-weapon IDs at vehicle
`+0x910/+0x928/+0x940` and remaining counts at `+0x91c/+0x934/+0x94c`.
At VA `0x43dc82..0x43dcb2` and corresponding slot-2/3 branches, weapon ID 0
uses signed division by ten and increments the quotient when a remainder is
nonzero; other installed weapon IDs use the remaining count directly. The
uninstalled ID -1 suppresses that slot. The drawing calls at
`0x43deb7..0x43dfe8` use DAT 230's weapon-ID frames and DAT 229's count
frames. On the 640x480 single-player strip, the three 16x16 icon origins are
`(2,462)`, `(28,462)`, `(54,462)` and the corresponding 8x16 amount origins
are `(18,462)`, `(44,462)`, `(70,462)`. `FUN_0043fda0` (RVA `0x3fda0`)
clamps negative frame indexes to zero and wraps by the bank frame count.
DAT 230 has nine RGB565 icon frames; DAT 229 has six count frames. REA/Ghidra
12.2 dossier `ev_00670d75dcab48bc0fb0b5e7f72a3d3d378be433e043e25a3f62c019de8bdaa0`
corroborates these branches; x86 instructions are authoritative.

Original isolated run `20261206T033759Z-1013846` prepared front ID 8 and
fired its only round. Its post-HUD frame at tick 649 displays that icon and
zero count. The original frame SHA-256 is
`36f1c8664d00e849a3ea5bd6f368fdba1994254af6c220f08984f11a15b890af`.
A separate native synthetic-profile frontend smoke bought and fired ID 8; its
frame at tick 480 has exactly the same RGB565 values as the original in the
16x16 icon region (256/256 pixels) and 8x16 count region (128/128). The two
cropped RGB565 byte streams have SHA-256
`f671be30bb5015f77fb8f666cc320a2bd6d5d813da3f552acd87310256d3da6b` and
`60931c4a21482f0a23decf8cdf56e5540d6abd3c807cc8696f2db5790b6110f0`.
The native full frame SHA-256 is
`10619cb42c5e7bdc6ca2333b45a5b6074e6adbb14f6a442fbf2d13f4f28de90a`.
This compares those two regions and loadout state only, not the full frame or
an original garage purchase.

Native frontend now displays all three front slots using the decoded resources
and current equipment state. A separate Missile fire/Ammo Up smoke confirms
the count reaches one after prepared collection; its captured count region
matches all 128 RGB565 pixels of DAT 229 frame 1. The smoke commands are:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --disruptor-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr12-front-hud-native
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --missile-fixture --ammo-pickup-fixture --track-count 1 --capture-output analysis/raw/qa-harness/mcr12-front-hud-refill
```

Static/unit coverage includes the machine-gun groups-of-ten calculation and
slots 2/3, but their original displayed frames have not been captured.
Rear weapons, special/extra indicators, blink/update timing, other resolutions,
and natural pickup-to-HUD flows remain open.

## Protection-block sound

For the canonical executable hash above, `FUN_0040ef00` (RVA `0xef00`)
checks protection byte `+0xb8c` and signed damage bounds `15 < damage < 1000`
at VA `0x40ef03..0x40ef1b`. If protected, `0x40ef1d..0x40ef4c` narrows the
vehicle XY doubles to float and requests positional sound resource 416 via
`FUN_00443e10`; it clears protection and returns zero at `0x40ef51..0x40ef5b`.
In `FUN_004117c0` (RVA `0x117c0`), `0x41197f..0x411986` skips the applied-hit
handler on zero, but `0x4119af..0x4119d2` still records the participant hit
mask and applies the weapon's expiry rule. REA/Ghidra 12.2 dossier
`ev_f9bc45c42fcd63a433313b3a6e506f810af1c722546d6e1e64a6d86a9602198a`
corroborates the projectile path; the x86 instructions govern this conclusion.

In isolated original run `20261206T033759Z-1013846`, the shim prepared an
ID-8 slot and one round, moved the owner into the two projectiles, and set
protection to 1 before tick 520. The original fired and processed the hits.
Its `AUDIO_TRACE=1` logged one request `tick=520 call=0x0040ef4c id=416
result=17` at XY `(5.482646465, -2.062221766)`. The post-step health changed
from 60 to 40 and source -1 to 0: this is the aggregate result of two shots,
not an individual hit trace. The audio log SHA-256 is
`1a5a6bda53ec7a65d61380d67e2ad81cd75d9960ef5387166ee6e02bbbf5f173`;
the state log is
`c224739139c22c1bf5070b617469c9470e1c4236de3ba0d56964c4fa8d0b5fa0`;
the shim is `ff592164e9645e723a3518b6afa699543c4ad1925e92a1fc53fe2e47e1860d0b`.
Headless smoke passed, the runner exited 0, media hashes matched before and
after and the profile was restored. The ignored config and trace are in
`analysis/raw/qa-harness/mcr12-shield-audio/`; reproduce using the headless
route in the shared destruction section, with `MODE=batch`, `FUN_TRACE=1`,
`AUDIO_TRACE=1`, `FUN_PREPARE_DISRUPTOR=1`,
`FUN_PREPARE_PROJECTILE_HIT=2`, `ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=650`,
`MAX_TOTAL_STEPS=3000`, `EXIT_ON_DONE=1`, and `KEY=500:620:0x40`.

Native damage handling records the blocked vehicle's XY at the point of the
block, including the existing environmental damage paths, and the race viewer
requests positional resource 416 after the update. The original's intermediate
ordering and environmental sound request have not been compared at runtime.
The following native smoke buys Laser and protection, prepares a self-contact,
and verifies one resource request with a dummy audio device:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --armor-fixture --track-count 1
```

This validates a prepared native request, not audible mixing, attenuation or a
natural opponent hit. The environmental block fixture tests event creation but
not original environmental contact or audio playback.

## Capture crossing and destruction ordering (static)

The canonical executable hash and image base are given above. In
`FUN_004201b0` (RVA `0x201b0`), vehicle destruction occurs at VA `0x420537`;
after carrier publication at `0x4207ee`, CTF calls `FUN_0040edc0` (RVA
`0x0edc0`) at `0x4208b6`. A successful crossing emits the score event and
replaces the flag at `0x4208bf..0x420918`. Only afterward does
`0x4209b9..0x4209d4` test the carrier-loss request; a successful capture has
already cleared the carrier and skips that test. `FUN_0040edc0` reads the
vehicle's previous and current two XY probes at `+0x710..+0x72c` and has no
active-vehicle guard. `FUN_0040c8a0` copies current probe coordinates to the
previous fields and builds the new coordinates at `0x40c8f3..0x40c932`;
`FUN_0040d380` clears active at `0x40d38d` without resetting those probes.
This is instruction-level evidence: a live original capture of simultaneous
crossing and destruction has not been obtained, and other side effects,
loss-request persistence, x87 edge rounding and probe updates remain open.

Native `FunFlagWorld::stage_update` now retains the pre-destruction probes,
then checks Capture before handling loss of a previously held flag. A prepared
native unit fixture crosses a line while the carrier becomes inactive and
checks one point and replacement. Existing natural sampled CTF capture is a
separate narrower observation, not proof of the simultaneous event.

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
  had been nonzero, decrements score in variant 0 with a floor of zero. The
  damage-path writer and its environmental exception are detailed below;
  natural runtime coverage of the penalty remains open.

### Deathmatch penalty latch: static writer

On the canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
Fun initialization calls `FUN_00407ce0` at VA `0x422b20` with the
participant loop index; `0x407cef..0x407d24` stores it at vehicle `+0xaa4`.
After unblocked `FUN_0040ef00` damage has subtracted health and saved the
source at `+0xa0c`, `0x40ef99..0x40efbf` sets byte `+0x9ec` exactly when
`FUN_0040c840` reports negative health and the supplied source equals
`+0xaa4`; otherwise it clears the byte. The protected damage path returns
earlier (`0x40ef0b..0x40ef5b`). Subsequent accepted damage can therefore
replace the latch before destruction. At `0x40d40c..0x40d432`, destruction
consumes a set latch, subtracts one point only in variant 0, floors score at
zero, and sends event 7.

The below-heightfield path `0x40a61b..0x40a631` instead sets health to -1,
stores the vehicle index as source, and clears the latch. Thus source equal to
the victim alone does not establish a penalty. These are static instructions,
not observed scoring events; other damage writers, exact update ordering,
finish guards and natural runtime behavior remain open. The native projectile
damage path now writes the latch only on accepted damage, the below-heightfield
path clears it, and the Fun destruction pass consumes it via the score helper.
The native lava (`0x4088f8..0x408903`), barrier (`0x4099de`, `0x409d15..0x409d24`)
and type-2 hazard (`0x40e55d..0x40e566`) paths now also update the latch after
their existing health subtraction, since these original calls supply the
vehicle's own index. Native Fun physics now receives the equipment protection
byte and applies the `FUN_0040ef00` bounds (`15 < damage < 1000`) to these
environmental paths. A native type-2 hazard fixture checks that a protected
20-damage contact consumes the charge, preserves health and an existing latch,
and still starts the hazard cooldown. This is instruction-supported native
coverage, not an original environmental-protection capture; the environmental shield sound timing,
other damage writers and the native finish guard remain open. Full dataflow and
runtime parity are unverified.

The source written by those environmental paths is also used by the original
destruction matrix guard at `0x4205a2..0x4205ef` (RVAs `0x205a2..0x205ef`).
Previously native Fun attribution only observed projectile hits, so an
environmental self-destruction could omit the diagonal result. Native physics
now reports accepted self-sourced environmental damage and below-heightfield
destruction to the Fun attribution tracker before projectile updates; a later
accepted projectile can replace that source, and a blocked hazard does not
replace it. The ordering corresponds to the original projectile manager call
at `0x4204e1` before the destruction pass. Native fixtures check type-2
damage, protection, falling, and attribution replacement; no original
environmental-destruction matrix trace or same-tick multi-source comparison
has been captured. An existing target-guided original Keep trace observes
source -1 to self 0 alongside a health decrease, and source -1 again on
respawn; the damage caller and matrix are not captured. A native type-2 hazard
fixture now exercises lethal damage through attribution and the self matrix.
The native lap-field guards remain incomplete. See
`MCR-12-FUN-KEEP-CARRIER-LOSS.md`.

The world-41 asset fixture also reuses the observed Laser self-hit geometry
with native-only prepared health 30 and score 1. Both shots reduce health to
-10, set the native latch and lead to score 0 after the native destruction
pass. A subsequent prepared original comparison is recorded below.

#### Prepared original lethal self-hit and score

In headless isolated run `20261205T123658Z-155779`, the driver navigated the
frontend interactively, selected one-player Deathmatch with score limit 10,
bought a Laser, and entered world 41. The QA shim fired it at tick 504. Its
research-only mode 7 set the shooter's health to 30, score to 1 and XY into
the active projectile path immediately before tick 520; it did not set the
penalty latch or projectile state. The post-step snapshot at tick 520 reports
health -10, score 0, source 0, latch 0 and active 0; these fields remain so
through tick 525. Tick 519 telemetry reports health 60 before preparation.
The cleared latch is sampled after destruction, not at the intervening damage
call. The native prepared fixture uses the same initial health, score and hit
geometry and reaches health -10, score 0 and inactive state. This is one
prepared original self-hit, not a natural score sequence or proof for other
damage sources, protection states or finish guards.

The six 24-byte post-step records in the ignored `qa-io/fun_penalty.bin` have
SHA-256 `8d273a4b363b54506f50ceb53ceb6b180c245cfa64928e9f510547ecc07e37ff`.
The isolated runner's Xvfb smoke passed; the dedicated prefix was stopped by
the driver after capture, the Wine entrypoint returned 0, and post-run mounted
and repository EXE/DAT hashes matched the canonical references above. The shim
SHA-256 was `240e8bb5d210529e6a26595103af89e4fe09420c37aa299575ccd29e75f0255f`.

An attempted original follow-up `20261205T123158Z-149270` used the headless
runner and a research-only shim mode that would prepare shooter health 30,
score 1 and XY at tick 520, without writing the latch or projectile. The first
two scheduled clicks failed to find a window; later clicks were sent on the
private Xvfb display, but the run produced no race telemetry or penalty trace.
The 150-second screen capture still showed the intro logo. Wine reached the
bounded timeout (entrypoint status 124) and the runner stopped its dedicated
prefix; post-run executable and DAT hashes matched the canonical values. This
attempt provides no original penalty observation and does not establish why the
frontend route failed. The opt-in probe and raw artifacts remain local; an
event-synchronized route is needed before claiming runtime verification.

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
multi-participant zero scores and ties, the original runout-to-zero update,
pause/resume and natural-timeout confirmation clicks. A later prepared-expiry run covers the timed `Ok` route. The observed one-player timer case does
not prove full original/native equivalence.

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
rather than assuming a drop at the death position. A target-guided natural
world-41 Keep run now observes the request byte, next-update carrier clear and
objective relocation, followed by active/full-health reset after 120 updates.
See the [natural and prepared loss traces](MCR-12-FUN-KEEP-CARRIER-LOSS.md).
The natural run is one boundary-targeted case; other ways to lose possession,
carrier-to-carrier transfer and respawn-position parity remain unverified.

## Native integration leads

The type-2 target record is already decoded by
`AsphaltDuellCoursePayloadView::checkpoint_segment`: `p0`, `p1`, and `kind`
map to the geometry and byte inspected by the original. The existing
`TimeTrialSession::update_probes` and `test_checkpoint_crossings` reconstruct
vehicle bumper trajectories and two-dimensional segment intersection;
`0x40edc0` accepts both intersection parameters in `[0, 1]` and does not test a
crossing direction. The native flag world shares this calculation. The coordinator publishes a
new carrier before testing the line, so acquisition and capture can be
considered within the same update; the exact contact/crossing combinations
still require runtime verification.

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

Runtime check (2026-12-07, pinned executable, batch-mode options probes): the
displayed slider value is stored unchanged for Deathmatch and Capture the Flag
and as value x 10 for Keep, at values 1, 40 and 100 for Keep and 1 and 100 for the
other two. See the [options mapping](MCR-12-FUN-KEEP-LATE-SCORE.md#options-slider-to-displayed-text-to-stored-limit-2026-12-07).

The loop initializes remaining time `+0x414bc` from configured duration
`+0x414b8` at `0x41f005..0x41f00c`. The race update calls the countdown
routine before testing whether to decrement time: at `0x421149` the countdown
sets `+0x41060` to zero when stage <= 2; `0x420bbf..0x420bd3` decrements the
remaining time only when the configured duration and `+0x41060` are nonzero.
The main loop increments `+0x41060` at `0x41f35c..0x41f372`. This supports
starting the time limit at the green stage rather than launch. A natural
one-minute CTF trace confirms the timer remains at zero through coordinator
tick 7558 and first becomes negative (`-1`) at tick 7559; the participant finish
count advances at tick 7560. The native one-based session counter maps these to
updates 7559, 7560 and 7561 respectively. See the [MCR-12 timer evidence](MCR-12-FUN-TIME-LIMIT.md)
for the trace, test and visible result panel. The completion check uses
remaining time < 0, not <= 0.

The ranking path prepares negative score keys at `0x420739..0x420756` and
sorts them ascending at `0x420a06..0x420a49`, swapping on a strictly greater
key only. The timed completion path copies those positions to the final
participant positions even when scores are zero. A natural one-player run
shows the `Race results` panel with rank 1 and 0 points, but it does not prove
shared ranks, tie declaration, or arbitrary-winner behavior. After all
participants finish, `0x42150f..0x421532` waits on `+0x41014` before returning
from the race loop; the trace ends with that timer at 1, so its zero transition
remains open. A later prepared-expiry run follows both `Ok` buttons to the Fun selector. See the [MCR-12 timer evidence](MCR-12-FUN-TIME-LIMIT.md).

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

On the canonical executable (SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
`FUN_0040d380` clears the electronics mask at `0x40d400` (RVA `0xd400`)
and the protection byte at `0x40d406` (RVA `0xd406`) during destruction.
The native Fun lifecycle now clears both at that transition; its fixture also
checks that an already inactive car does not repeat this cleanup.

In isolated run `20261205T131749Z-203807`, research-only
`FUN_PREPARE_SELF_DESTRUCTION=3` set health -1, source 0, mask 1, first
counter 360 and protection 1 before the original coordinator update at tick
400. The post-update row is `(tick=400, health=-1, active=0, mask=0,
counter=359, protection=0)`; tick 519 still has those values, and tick 520
reports health 60, active 1, mask 0 and protection 0. The native lifecycle
fixture independently verifies the same destruction-time mask/protection
outcome and the 120-update inactive interval. It does not compare the
counter at the same point in the update. This is a prepared destruction,
not a natural hit or full state/pose comparison.

The 126 six-word rows in ignored `qa-io/fun_destruction_cleanup.bin` have
SHA-256 `f217b8cb09a0b810836afe29ca71c236ed6e96e77f8a835e049782eb2495257a`;
the shim SHA-256 was
`5d448036673ad3eab58e4179fa5bc5c378f386c6e37ad00c5705bd4709987843`.
The headless isolation smoke passed, the shim verified its canonical hooks,
the runner exited 0, and mounted and repository EXE/DAT hashes matched after
the run. Probe configuration and field layout are in
`docs/QA-HARNESS.md`; the local compact trace is under
`analysis/raw/qa-harness/mcr12-destruction-cleanup/qa-io/`.
To reproduce with the verified read-only media mounted at `/mnt/asphalt`, build
the shim and use the headless runner (the click timing is specific to this
frontend route and may need adjustment):

```sh
python3 analysis/scripts/mcr_qa_harness.py build-shim
analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt
mkdir -p analysis/raw/qa-harness/mcr12-destruction-cleanup
printf 'MODE=batch\nFUN_TRACE=1\nFUN_PREPARE_SELF_DESTRUCTION=3\nALLOW_FALSE_START=1\nMAX_SIM_TICKS=650\nMAX_TOTAL_STEPS=3000\nEXIT_ON_DONE=1\n' > analysis/raw/qa-harness/mcr12-destruction-cleanup/config.txt
MCR03_TIMEOUT_SECONDS=180 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=170 \
  analysis/scripts/run-mcr03-wine.sh \
  --qa-shim-config analysis/raw/qa-harness/mcr12-destruction-cleanup/config.txt \
  --qa-io-dir analysis/raw/qa-harness/mcr12-destruction-cleanup/qa-io \
  --click-after 30 320 240 --click-after 43 80 154 --click-after 55 80 398 \
  --click-after 61 531 411 --click-after 63 444 449 --click-after 67 320 96 \
  --click-after 73 245 299 --click-after 79 439 432 --click-after 86 55 440 \
  --click-after 90 443 449 /mnt/asphalt
```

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
At that point the next useful experiment was to sample coordinator
carrier/position fields `+0x41440/+0x41444`, participant score `+0xaf4`, and
remaining timer `+0x414bc` around a controlled pickup and capture crossing.
The later natural run below closes that single-world CTF observation; it does
not close other interaction or placement gaps. See COMPARISON.md for the
current evidence boundary.

## Later natural CTF pickup and capture (2026-12-03)

Isolated one-player world-41 run `20261203T230846Z-2352065` used an interactive
QA controller that read the current objective coordinates and supplied only
keyboard steering/throttle. No car, objective, carrier, score, or timer state
was written. The user's profile was restored byte-for-byte. Full trace
provenance, hashes, sampled positions, and the limitation to target-guided
natural driving are in
[MCR-12-FUN-NATURAL-PICKUP.md](MCR-12-FUN-NATURAL-PICKUP.md).

The objective at `(3.28125, -3.75, 0)` was not collected at coordinator tick
614. At tick 615 carrier changed from `-1` to `0`, with score still 0. After
driving through the world-41 kind-2 line, tick 921 still had carrier 0 and
score 0; tick 922 cleared the carrier, raised score to 1, and placed the next
objective at `(-2.34375, -0.9375, 0)`. This is the first natural original CTF
pickup/capture/relocation cycle in the retained trace. It is one guided run,
not hand-play evidence, full native physics parity, or a result for Keep or
other worlds.

The native flag-world test now compares the tick-614/615 contact boundary and
the final tick-920/921/922 carrier/crossing samples. The test omits the
intermediate drive poses and resets probe history before the last window, so
it verifies discrete transition behavior only. The original capture test is `FUN_0040edc0`, called by the coordinator;
this event alone does not verify every probe or crossing boundary.

## Later natural Keep pickup and first periodic point (2026-12-03)

Isolated one-player world-41 run `20261203T233211Z-2383912` entered Keep the
Flag with a one-minute limit and no state preparation. Its target-aware QA
controller read the objective position and sent keyboard steering/throttle
only. The original picked up at tick 829 and awarded the immediate point; the
counter sampled 239 after that update. At tick 1068 the carrier still held one
point and the counter was zero. At tick 1069 the original awarded the first
periodic point and reset the counter to 240. The profile was restored. This
confirms one naturally reached pickup and one periodic award, not later awards,
carrier loss, finish guards, other worlds, or full vehicle parity. See
[MCR-12-FUN-NATURAL-KEEP.md](MCR-12-FUN-NATURAL-KEEP.md) for trace provenance,
hashes and the native sampled comparison.

The native test replays the tick-828 reject/tick-829 pickup boundary through
`FunFlagWorld` and contact geometry, then advances the actual session at a
fixed captured carrier pose to check the zero-counter sample and point at
relative updates 240/241. Vehicle motion between samples is not replayed.

A separate world-41 run observed the next periodic event from a prepared
score-14 baseline: after the original pickup state was verified as carrier 0,
score 1 and counter 239, the QA shim changed only the score. The original
counter reached zero at tick 739 and the coordinator awarded score 15/reset
240 at tick 740. This does not establish an uninterrupted natural award after
the thirteen naturally observed periodic points; see
`MCR-12-FUN-KEEP-LATE-SCORE.md`.

## Original CTF state snapshot, world 41 (2026-12-03)

Bounded isolated Wine run `20261203T130340Z-1402390` used the canonical
hash-pinned executable and the QA shim with `FUN_TRACE=1`. The shim hooks the
race update and records coordinator state after each original update; it also
controls the virtual clock, so this is an instrumented run. No game state was
injected. The selected mode field was 1, course resource was 41 and participant
count was 1. The first 1,467 recorded updates had ticks 0 through 1466, score 0
and carrier -1. The objective words at coordinator `+0x41444`, `+0x41448`,
`+0x4144c`, interpreted as IEEE 754 float32, were (-3.75, 2.8125, 0.0)
throughout. The instruction sequence at `0x42311a..0x42314e` copies those three
words from the position passed to type-11 object creation. Layer, candidate
index, RNG state and actual pickup remain unobserved in this run.

The root captures at 103 and 118 seconds are byte-identical and show the race,
`PTS: 0`, and a minimap. This does not determine why the earlier uninstrumented
run produced black captures; it also does not establish a frame-by-frame
presentation timeline. The session ended at the runner timeout. Raw state and
images are retained under ignored `analysis/raw/qa-harness/fun-observe` and
the run directory above; they are not included in the repository.

In the first run, the native candidate generator includes the observed XYZ as
candidate 356, face 117, layer 0, among 509 candidates. This only establishes
that the point exists in the native list; the original face and ordering were
not recorded by that version of the probe.

A second isolated, clock-controlled run `20261203T130811Z-1411420` on the same
world recorded 1,672 post-update rows. Initial objective XYZ was
`(0.46875, 2.34375, 0.0)`, selected face 340, candidate count 509, RNG state
`0xd7ebc3ec` and RNG call counter 121. These stayed constant through the sampled
updates; carrier remained -1 and score 0. The two observed positions differ,
but the initial seed and calls before placement were not sampled, so this does
not by itself determine why they differ or establish reproducibility. The
original candidate count in the second run equals the native count for world
41; at the time, that count alone did not prove candidate ordering. A later
original trace captured the complete compact list and matched its native
ordering; placement selection and expanded position/layer remain separate
comparisons (see [candidate-list evidence](MCR-12-FUN-CANDIDATE-LIST.md)).

The first sampled RNG word in the second run gives 22507 after the original
shift/mask, and scaling by 509/32767 gives index 349. Native candidate 349
has the same XYZ and face 340, with layer 0. This is consistent with that
word being the placement draw; the probe starts after placement and does not
observe the call directly. The asset regression checks this selected candidate
and the later complete compact-record ordering, not the original seed sequence
or all placement attempts.

Run `20261203T131225Z-1418432` used the same isolated QA shim with a scripted
Up input for simulation ticks 400 through 999. The original CTF world was 41;
the initial objective was `(0, 0.46875, 0)`. The car started at approximately
`(5.483, -2.439, 0)` and was still there at tick 399. By tick 600 it was at
`(5.159, 0.079)` with health 50 instead of 60; by tick 999 it was at
`(4.268, 0.848)` with speed approximately 0.018. This input did not reach the
objective: every recorded carrier was -1 and every score was 0. The loss of
health and low speed show the route needs further investigation; they do not
identify the collision or its cause. The run was instrumented and controlled,
not a natural unmodified play session.

In isolated instrumented CTF run `20261203T131543Z-1424530`, the opt-in
`FUN_PREPARE_PICKUP=1` experiment changed only car XYZ immediately before
tick 500, from approximately `(5.483, -2.439, 0)` to the initial flag location
`(-2.8125, 4.21875, 0)`. The original post-step snapshot at tick 499 had score
0, carrier -1 and the initial flag position. At tick 500 it had score 1,
carrier -1 and replacement position `(0, -5.15625, 0)`; telemetry confirmed
the prepared car position and unchanged health 60. The snapshot is taken
after the whole coordinator update, so intermediate contact, carrier and
crossing events are not individually observed. The instantaneous relocation
can create a swept crossing and is not a naturally driven capture. This
shows a score and replacement transition under that prepared state, not the
conditions for ordinary pickup or crossing direction.

Isolated state-prepared Keep the Flag run `20261203T131859Z-1430464` selected
variant 2 on world 41. The shim placed car XYZ at the objective before tick
500; it did not set carrier or score. Post-update records showed carrier 0,
score 1 and counter 239 at tick 500. Score advanced to 2 at tick 740 and then
to 3, 4 and 5 at ticks 981, 1222 and 1463. The recurring increments are 241
updates apart; the first follows the pickup snapshot by 240 ticks because that
snapshot already contains the first counter decrement. This confirms the
observed cadence after a prepared contact, not a naturally driven pickup or
the behavior of carrier loss, pausing, and completion.

## Flag score sound requests

For the canonical executable hash above, x86 in `FUN_004201b0` (RVA
`0x201b0`) calls score event 3 and then requests global sound resource 422
at VA `0x4208ea..0x420905` after a successful Capture crossing, before flag
replacement. The periodic Keep award calls score event 3 and requests resource
424 at `0x420943..0x42097e`, then resets the counter. The initial Keep pickup
award at `0x4207f6..0x420820` does not make that 424 request. REA/Ghidra
12.2 output `ev_4c48aa1a77cb52e4f5a9bf7d31dc893c04e76e26bf523e1eabeb5c8cd6216d02`
corroborates the paths; the x86 instructions are authoritative.

In isolated original run `20261206T025648Z-963740`, a synthetic profile and
`FUN_PREPARE_PICKUP=1` placed car 0 at the flag on tick 500; the original
performed the pickup and scoring. `FUN_PREPARE_KEEP_CARRIER_DESTRUCTION=1`
then prepared destruction after score 2. Lifecycle telemetry records score 1,
carrier 0 and counter 239 at tick 500, then score 2 and counter 240 at tick
740. `AUDIO_TRACE=1` records `tick=740 call=0x0042097e id=424 result=19`;
there is no 424 request at pickup. Audio-events SHA-256 is
`0271c69553776ee20ff1505eceaf1e81ed2511130d000979025e8f7d51c4214a`;
lifecycle SHA-256 is
`bd06341774c07d9c5fbd9db998f1b8cd3e9a325f692d20ba9053568a0025afe1`.
The local ignored probe and configuration are under
`analysis/raw/qa-harness/mcr12-score-sound-keep-driven/`; the isolated runner
was driven through its `drive.cmd` after its headless isolation smoke passed.
After capture, the wrapper timed out waiting for the runner to exit; its
cleanup restored the profile, and no Wine or Xvfb process remained. This
observation is a prepared single-player request, not an audible-output match.

Native `FunModeSession` queues score events; the drive loop forwards them to
the viewer, which requests 422 for Capture and 424 for periodic Keep. Native
unit tests cover the periodic boundary, loss, capture and reset. These prepared
frontend fixtures check the resource requests with dummy audio:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --objective-fixture --track-count 1
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode keep --objective-fixture --track-count 1
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode keep --fatal-flag-fixture --track-count 1
```

The original Capture sound call has static support but no audio trace. Native
callbacks run after the session update, so intermediate ordering against flag
replacement is not established. Audible timing, volume, mixing, and other
score or multiplayer situations remain unverified.

## Capture record selection, placement fallback and rule-order fixtures (audit)

Canonical SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`;
VAs below (RVA = VA - 0x400000). Instruction-level evidence, no new runtime trace.

- Setup `0x422d8b..0x422db9` scans `[esi+0x8410]` 60-byte records from
  `[esi+0x8358]` for the first byte `+0x26 == 2`. On a match, `je 0x422daf`
  stores that single pointer in `[esi+0x41454]` and no further record is read.
- Capture `0x420893..0x4208ca` runs only for variant 1 (`[esi+0x4143c] == 1`).
  It passes `[esi+0x41454]` to `FUN_0040edc0` (RVA `0x0edc0`) against the
  carrier at `[esi+0x41440]`. Other kind-2 records are never tested, and the
  crossing helper has no direction test. Non-carrier vehicles cannot score.
- Native first-kind-2 selection therefore matches this evidence. On worlds
  41-51, every canonical course has exactly one kind-2 record, so first-only
  and all-segment selection cannot diverge on shipped data.
- Placement `FUN_00423060` (RVA `0x23060`): 20 draws (`mov eax,0x14`, loop
  `0x42307a..0x423114`). A draw is rejected only when `FUN_0040d7c0` reports
  proximity to a vehicle. After 20 rejections the routine jumps to `0x42311a`
  and uses the last draw, which may be occupied. Native `FunFlagWorld::place`
  has the same fallback. "Never occupied" holds only when a draw within 20
  is unoccupied.
- `tests/fun/fun_capture_zone_asset_test.cpp` (asset-gated, `fun-capture-zone-local-asset`)
  checks, for worlds 41-51: candidates lie on their recorded face and layer;
  the capture line lies on drivable faces; candidates share a face-adjacency
  component with the line. That component check is a weak proxy: every candidate
  is in the line's component, so it does not model layers or barriers. It also
  runs a pickup, capture, replacement and pickup cycle through `FunFlagWorld`,
  with the replacement outside the `0x40d7c0` proximity rule. Native-only.
- `tests/fun/fun_flag_rule_order_test.cpp` (`fun-flag-rule-order`) encodes native
  ordering for capture then score-limit finish, CTF minute finish at tick 7560
  while carrying, Keep minute finish with 30 points, Keep score finish at tick
  2529 (limit = value x 10), the counter boundary at destruction, pause leaving
  the counter untouched, reset clearing flag, carrier and counter but not the
  RNG stream, and the two-participant cases (pickup, capture credit, carrier
  destruction, respawn, simultaneous crossing, simultaneous contact). Evidence
  level: static ordering plus native-only regression. No original trace.
- Open: whether contact is accepted during countdown (`FunFlagWorld` does not
  gate contact by countdown); whether the original keeps the carrier after
  finish; the same-tick boundary award before loss; Keep and CTF tie handling;
  whether replacement can repeat the same location; the original's
  multi-participant contact order.

## Replenishment lead from original object dispatch

Static instructions of the pinned executable identify a concrete candidate
for ammunition replenishment. In the kind dispatch at `0x40fcd0`, table
`0x410134` maps interaction kind 22 to branch `0x40ffd5`. The branch sends
event 5 to `0x40eb50`, calls `0x40ed20` on the contacting vehicle, marks the
object inactive (`object+0x10 = -1`), increments manager `+0x58dc`, and takes
the common positional sound path. `0x40ed20` loops over three records at
vehicle `+0x914` with stride `0x18`, writing each record's `+8` as the
32-bit product of its `+0` and `+4`. It also writes `+0x964 = +0x95c *
+0x960`, copies `+0x974` to `+0x978`, and copies byte `+0xb09` to `+0xb8c`.
These assignments are original instructions, but the meanings of every field,
the object definition(s) that map to kind 22, spawn and re-arm behavior, and
the connection to the Ammo Up banner still require tracing and runtime proof.
Do not equate event 5 with a banner from resource order alone.

The existing definition-table analysis identifies definition 10 as interaction
kind 22. The coordinator update at `0x42078e..0x4207a9` examines manager
`+0x58dc` (coordinator `+0x40fe8`) and calls the placement routine
`0x422e00` with definition 10 once for each counted event. The contact branch
increments that same counter. The placement routine calls the RNG at
`0x422e56` and creates the requested definition through `0x40f630` at
`0x422fcf`; its full candidate and retry rules still need to be recovered.

The vehicle field `+0x964`, restored by the kind-22 handler, is decremented in
the input-controlled branch at `0x40b163..0x40b1e5` after an object is
created, with a nonnegative equipment ID at `+0x958` and a positive count
required. This supports a consumable count and replenishment interpretation.
The exact equipment identity, all three front-slot field semantics, and the
visible banner still require independent confirmation. The same replenishment
helper is called during Fun initialization at `0x422d19`, so initial equipment
state and collection share that reset path.

Fun initialization `0x422bf9..0x422c37` calls `0x40cea0` for three equipment
slots using descriptor values and a per-item table; `0x422c39..0x422c57` calls
`0x40cf30` for a fourth slot, and `0x422d19` invokes the shared refill helper.
The frontend now copies its selected `VehicleLoadout` into the Fun race record
at launch. This preserves configuration at the handoff only; item-ID mapping,
runtime slot initialization, firing, and replenishment are not yet implemented.

In isolated run `20261203T132526Z-1441067`, the research shim found a live
definition-10 record and moved car XYZ to it before tick 500. The car had no
equipped weapons in this run: all sampled front-slot quantities and capacities
were zero, and rear equipment ID was -1. The sampled replenishment fields
remained unchanged throughout 1,416 records. The post-update manager counter
also remained zero; since the coordinator may consume the counter in the same
update, this does not prove whether contact occurred. The relocated car's
post-step layer was 61, unlike its original layer 0. Therefore this run cannot
establish successful pickup, refill, or banner behavior. Repeat with verified
equipment, an observable before/after quantity, and a contact-level event hook.

In isolated state-prepared run `20261203T132854Z-1448042`, the shim set the
first slot's `+0x914=3`, `+0x918=4`, `+0x91c=0` before tick 499 and placed
the car at a live definition-10 object before tick 500. Post-update snapshots
showed `(3, 4, 0)` at tick 499 and `(3, 4, 12)` at tick 500. This is consistent
with the original kind-22 refill handler's multiply-and-store behavior. The
slot values and car position were injected, so the run does not demonstrate a
legitimate loadout, ammunition consumption, a natural pickup, or the banner.
The post-update probe does not isolate the contact handler call; event order and
audio/visual feedback still need dedicated observation.

### Pickup replacement ordering and destruction

Static x86 on the canonical executable (SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`)
shows that `FUN_004201b0` calls the object contact pass `FUN_0040f900` at
VA `0x4204ec` (RVA `0x204ec`). It then processes newly destroyed active
vehicles at `0x420512..0x4205f2`, including `FUN_0040d380` and effect creation,
before calling replacement placement `FUN_00422e00` for definition 9 at
`0x42077e` and definition 10 at `0x42079e`, in that order. This establishes
instruction order, not a runtime trace of simultaneous collection and death.

The native drive loop now separates contact and replacement around
`FunVehicleLifecycle::post_step` and combat destruction bookkeeping. A native
fixture verifies contact leaves RNG unchanged and defers replacement until the
explicit replacement phase, even after the car becomes inactive. Native
destruction effects are not fully reproduced. In particular, the particle
burst `FUN_00410460` calls `FUN_0044fcb0` at `0x41048e`, `0x4104c5`,
`0x4104dc`, `0x4104f9`, `0x410583`, `0x4105a5`, and `0x4105c7`; that RNG
reads and writes `0x470c4c` (`0x44fcb0..0x44fcd4`). Pickup placement calls
`FUN_0044ec20`, which reads and writes a different state, `0x46f1ec`
(`0x44ec20..0x44ec51`). Thus the burst's draws do not directly advance the
pickup RNG. Other intervening effects and indirect consumers have not been
fully traced, and simultaneous collection/death has not been compared at
runtime. Full ordering equivalence remains unverified.

The exported `analysis/inventory/callgraph.json` was also searched transitively
from the direct callees between contact and replacement: `0x40c840`,
`0x40d380`, `0x410460`, `0x407850`, `0x40eb50`, `0x413220`, `0x40b460`,
`0x40c280`, `0x40c8a0`, `0x44ce00` and `0x40c9f0`. No path to
`FUN_0044ec20` appears in that exported graph. This is a bounded static graph
result: unresolved indirect calls and direct writes to the RNG state are not
ruled out, and no runtime RNG sequence is established by it.

The portable `fun_refill.hpp` models the instruction-level assignments in
`0x40ed20`, including 32-bit multiplication wrap. A focused test covers the
prepared original `(3,4,0) -> (3,4,12)` observation, the other copied fields,
and multiplication wrap. This helper is not yet connected to a world pickup or
equipped weapon state; it does not constitute functional in-game ammunition
replenishment.

Instrumented original run `20261203T133251Z-1455454` captured the initialized
nine 56-byte records at coordinator `+0x2dd4c`. For IDs 0 through 8, the
32-bit word at record `+0x20` was `10, 1, 1, 1, 1, 1, 1, 1, 1`; the float at
`+0x24` was approximately `0.2, 0, 0, 0, 0, 0, 0, 0, 0`. In the Fun initializer
`0x422bf9..0x422c2b`, these are passed to `0x40cea0` for each front slot;
the integer is stored in slot `+0x918`, and the descriptor value at `[ebp]`
is stored in `+0x914`. The latter needs confirmation against a legitimately
configured weapon and its level before using the table as a loadout mapping.
The capture alone does not identify the operational behavior of each weapon.

Instrumented run `20261203T133558Z-1460066` increased the Fun money slider,
purchased the first Weapons cell (Laser, ID 4) in the original garage and
entered CTF. The garage capture shows the installed item and one level bar;
the first race snapshot reports front fields `+0x914/+0x918/+0x91c = 1/1/1`.
This supports the level-one initialization mapping, while higher levels and
other weapons still require runtime confirmation. The native Fun race handoff
now converts selected front cells through the original display-to-ID mapping
and initializes these three refill records with the captured table. The race
simulation does not yet consume that state or support firing or pickups.

Instrumented run `20261203T134025Z-1465920` bought a level-one Laser in the
original garage and entered world 41 CTF. A scripted Left Control hold was
active at simulation ticks 500 through 619. The driver's observed button bit
became 1 at tick 504, and the first front-slot remaining field changed from 1
to 0 at that same post-update snapshot. No further decrement occurred during
the hold. This supports consumption of one unit by that input and loadout; it
does not yet characterize the projectile, hit detection, rate at higher levels,
or refill feedback. The QA input is scripted and the shim controls timing.

In isolated run `20261203T134343Z-1470414`, a Laser was purchased in the
original garage and entered CTF with first-slot fields `(1,1,1)`. Scripted
Left Control made the remaining field fall to zero at tick 504. The shim then
changed only car XYZ to a live definition-10 object before tick 650; the
post-update remaining field returned to one at tick 650. This connects a
normally configured and consumed weapon to replenishment after a prepared
contact. The position change was injected, so it is not evidence of naturally
driven collection. The visible banner, sound and intermediate contact call
were not independently captured in this run.

The definition-10 replacement routine `0x422e00` uses a different placement
path from the flag grid. It allows ten candidate attempts. Each attempt calls
the same RNG four times: one draw selects a 28-byte face record from the face
count, and three draws produce float weights using constants at `0x45cf98`
and `0x45c4ec` (approximately 0.00001831 and 0.2). Instructions at
`0x422ef1..0x422f59` interpolate the three indexed vertices in two stages.
The resulting face layer is read as a signed byte at record `+0x0c`. Each
participant is checked through `0x40d7c0` with XY threshold 0.4; an occupied
candidate retries, and after ten attempts the last candidate is used. The
selected definition, position and layer are passed to `0x40f630`. Successful
creation also calls an effect routine and sound resource 423. These are static
findings; exact floating-point rounding, initialization count and original
spawn sequences still need runtime comparison. In particular, reusing the
flag's 64x64 candidate list would be an unsupported substitution.

At this stage, the standalone `place_fun_refill` reconstruction sampled a face and three
interpolation weights with four draws per attempt, tests participant proximity,
and retains the last acceptable in-bounds sample after up to ten attempts.
It safely skips an out-of-range RNG endpoint or invalid native face. Synthetic
geometry checks cover triangle membership, layer, and deterministic replay.
Native float arithmetic and original x87 rounding have not been compared, and
this initial helper had not yet been wired to item lifecycle or shared gameplay RNG; later sections describe the subsequent integration.

Instrumented run `20261203T134817Z-1476270` captured eleven active
definition-10 objects on world 41 and the initial post-update RNG state
`0x5af653d7` (call counter 125). Reversing the LCG from that state and trying
the native four-draw placement against the captured positions produced an XY
match within 0.001 for each of the eleven objects. One match (object 21,
seed 1974521056, face 391, XY approximately `5.9310417, -5.1698823`) is now
an asset regression. This is an inferred reconstruction of earlier states,
not a direct trace of each placement call or proof of retry behavior. The
native interpolation gives Z=0 for that face while the stored object has
Z=0.01. The original object constructor `0x40f889..0x40f899` adds an offset
from its definition data after copying the placement position; exact offset
selection needs confirmation before presenting the native object.

Static `0x421920..0x421b65` accumulates the 3D triangle areas and multiplies
the total by the selected type density before converting to an integer. The
Fun table selects definition 10 at density 0.1 for variants 0 and 1 and 0.13
for variant 2. Native `initial_fun_refill_count` reconstructs that calculation
and caps it at the original pool capacity of 600. For world 41, the native
calculation returns 11 at density 0.1, matching the eleven active objects in
the original CTF snapshot. This is one runtime count comparison; the Keep
density, other worlds and floating-point boundary cases remain unverified.

`FunRefillWorld` provides a portable one-vehicle lifecycle: initialize bounded
definition-10 placements, test original-shaped contact at radius 0.05, apply
the recovered refill assignments, remove the contacted object and request a
replacement. A synthetic test covers contact, refill, replacement, inactive
vehicle and reset. The 0.01 object-height offset is based on the captured
world-41 objects and may depend on theme; at that point this module was not integrated
into the race, renderer or shared RNG; later sections supersede this status. Exact original multi-object ordering,
spawn failures, sounds and visual feedback remain unverified.

The original definition initialization at `0x40f44f..0x40f50e` has a separate
13-entry visual lookup table starting at stack `+0x50`. Definition index 10
there selects effect ID 122 (`0x7a`), resolved through the DAT 357 effect
manager at `0x40f50e..0x40f52e`. This is a static visual lead, not yet a
decoded or runtime-verified sprite. At `0x40f889..0x40f899` the object
constructor adds the selected visual metadata offset to placement Z, explaining
why logical placement and stored object coordinates can differ. The exact
effect-122 payload, frame selection, theme behavior, and offset must be decoded
before the native race renders the item.

Effect ID 122 in DAT 357 begins at resource-relative offset 704428; it is a
one-frame BM15 bank (28x15, origin -14,-10). The original definition table
selects this effect for definition 10. The native viewer now reads that bank
and draws active refill objects; its current compositor is not depth-sorted.
The native Fun drive loop initializes and updates `FunRefillWorld`, refills the
front-equipment state upon contact, and regenerates collected objects. A
three-mode, one-track frontend smoke passed, as did the focused Fun session,
flag, candidate and canonical-asset tests. That integration initially used a separate seed of 1 and lacked weapon
firing and feedback; later sections document the shared generator, firing,
and pickup changes. Height and depth ordering remain approximate.

In instrumented run `20261203T135714Z-1487922`, the purchased Laser's count
fell from 1 to 0 at tick 504. The shim prepared car XYZ at a definition-10
object before tick 650, and the count returned to 1. Post-HUD full-frame
captures show no banner at tick 649 and the orange `Ammo up!` banner at ticks
650, 656, 662 and 674. This confirms feedback for the prepared contact, not
natural driving or the complete visibility interval. The native viewer now
draws DAT 234 on collection and uses the statically identified 180-update
event duration; exact blink, priority, color and sound remain unverified.
The native capture-mode frontend smoke passes after the integration, but it
does not exercise or compare this banner.

The original front-slot firing gate at `0x40af6d..0x40afbf` increments the
slot counter every update. A nonnegative interval uses the held button; a
negative interval uses the edge-triggered input mask. It checks the counter
against the interval, rejects a negative weapon ID, resets the counter for an
installed weapon and only creates a shot when its remaining count is positive;
the successful path decrements that count at `0x40b0e3..0x40b0f6`. The portable
`FunWeaponTrigger` models this gate and its 32-bit counter. Focused tests cover
edge, held, empty and interval behavior. The component is not wired into the
race because weapon entities, motion and damage are still under investigation;
consuming ammunition without the corresponding original attack would not
reconstruct the observed interaction.

Instrumented run `20261203T140427Z-1497136` bought the Laser and fired it in
world 41. Post-update manager snapshots contained two projectile records at
tick 504, with positions approximately `(5.45265,-2.3,0.04)` and
`(5.51265,-2.3,0.04)`, direction `(0,1,0)`, speed field 6 and weapon ID 4.
At tick 510 their Y values were -2.0 and other listed values stayed the same.
This supports two parallel projectiles separated by 0.06 and 0.05 units of
movement per update in this stationary, straight-ahead case. The captured
weapon definition has count 2, spread 0.06 and speed 6. `FunProjectileMotion`
models only that simple positional step; a focused six-step test matches the
captured displacement. Collision, lifetime, moving-car launch, rendering and
damage remain unverified and the helper is not connected to gameplay.

For the captured Laser definition (ID 4), `0x41165e..0x4116a7` initializes
the projectile lifetime word to 32767 when definition float `+0x1c` is zero;
the two captured records had lifetime 32766 at tick 504 and 32760 at tick 510.
This is an upper lifetime, not a measured survival duration: geometry and
vehicle contacts can end the projectile earlier. The update at
`0x4117c0..0x4119d8` queries course candidates, calls the existing original
edge-motion routine `0x412ad0`, checks participant intersections through
`0x40a680` and invokes damage through `0x40ef00`. The weapon definition's
damage parameter is 20. Owner exclusion and per-participant hit masks are
present in that path, but their complete semantics and the actual hit/damage
ordering need further runtime validation. A straight-line extrapolation alone
is therefore insufficient to reconstruct gameplay collisions.

In instrumented run `20261203T140907Z-1503153`, the two Laser projectiles
were present at ticks 504 and 510 with lifetime words 32766 and 32760. The
manager count was zero at ticks 600, 700 and 1000. The snapshots bound their
removal to that interval but do not identify the exact tick or cause. A compact
per-update trace is needed to connect their last position to a barrier or
another original removal path.

Instrumented run `20261203T141222Z-1507539` recorded the Laser manager on each
update from tick 500 to 650. The count rose from zero to two at tick 504,
fell to one at tick 545, and to zero at tick 547. At tick 544 the two XY
positions were approximately `(5.45265,-0.30)` and `(5.51265,-0.30)`; the
remaining record was `(5.45265,-0.25)` at tick 545 and `(5.45265,-0.20)`
at tick 546. A read-only scan of decoded world-41 layer-zero face edges near
those paths did not identify a matching edge under the inspected filter. This
does not rule out other collision geometry or establish the removal cause;
dedicated collision-handler instrumentation is still needed.

### Instrumented Laser edge collision

In isolated hash-pinned run `20261203T141642Z-1513263`, the QA shim
intercepts the original call at `0x4118a2` to `0x412ad0` and records
projectile state immediately before and after that call for ticks 540–550.
The purchased level-one Laser produces two shots. Both pass through the call
unchanged at ticks 540–544. At tick 545 slot 1 changes its final word from
`0x7fd600fe` to `0xffff00fe` and its Y from approximately -0.2500008 to
-0.2752561; at tick 547 slot 0 changes from `0x7fd400fe` to `0xffff00fe`
and Y from approximately -0.2000008 to -0.1753459. The upper signed halfword
is the lifetime field, so the edge routine marks each shot for removal while
adjusting its position. This establishes the cause for this specific pair of
shots; it does not establish the collision geometry or behavior for every
weapon. The hook and scripted firing make this an instrumented observation.

The native swept-edge query now uses the existing collision-world face grid,
face layer and negative-neighbor boundaries. A canonical-asset regression
replays the two observed world-41 segments and matches both original impact Y
coordinates within 0.00002. A synthetic test covers layer filtering and an
edge with a neighbor. This checks the geometric intersection only: weapon
behavior, face-height guards, effects, projectile lifetime and damage are not
integrated or verified by that test.

The non-homing branch at `0x411390` spreads projectile origins symmetrically
along the transformed muzzle vector using definition float `+0x2c`, then
interpolates them by `i/(count-1)` (or zero for a single shot) and normalizes
the common direction. The new native helper models this branch, including its
500-slot bound. Its focused Laser test uses muzzle inputs inferred from the
observed post-update snapshot and recovers both positions; it does not yet
verify the vehicle-to-muzzle transform, firing integration or homing weapons.

In instrumented run `20261203T142159Z-1520339`, a tick-504 car snapshot
paired the two projectile records with the actual launch transform. Car XYZ
was `(5.4826464692, -2.4392135367, 0)`, the local muzzle point at car
`+0x7f0` was `(0.0892138705, 0, 0.04)`, and the unscaled orientation was a
quarter turn. The post-update projectile positions were `(5.45264626,
-2.29999971, 0.04)` and `(5.51264668, -2.29999971, 0.04)`, direction
`(-4.37e-8, 1, 0)`. Static instructions `0x4081d0..0x408208` set muzzle X
from the model half-extent; `0x407e7c` initializes its Z to 0.04. The new
`fun_weapon_muzzle` helper followed by the straight-shot helper and one
movement step reproduces both captured positions in a focused test. This is
one stationary, level pose; slopes, all models and moving-car launch timing
remain unverified.

A canonical world-41 asset regression composes that muzzle transform, Laser
spread, motion and swept-edge query: from the captured stationary pose, the
two hits occur at ticks 547 and 545 respectively, matching the original
instrumented edge trace. It does not cover height/weapon collision guards,
damage, animation, other terrain or moving-car firing order.

`FunFrontProjectileWorld` connects the ID-4 trigger, ammunition count, two-shot
spawn, movement and boundary check to native Fun sessions. The front-slot
bindings come from the selected driver; holding the edge-triggered Laser does
not repeat. Reset clears the projectile pool and trigger state. The world-41
asset regression exercises the combined pool and matches the observed shot
counts on ticks 504–547. Only this stationary, level Laser path has been
compared: vehicle collision and damage, other weapons, ground transitions,
impact sound/effects and original projectile rendering remain open. Native
presentation currently uses a small white projected marker; it is an explicit
approximation, not original art. The initial collision altitude baseline uses the car ground height; it is not validated for airborne launch or slot reuse.

Native frontend smoke on world 41 bought the Laser through the garage and
fired it in Capture mode. The tick-scripted variant consumed the one round
and reported two shots at tick 400. A second paced run sent left Control via
an isolated Xvfb display, exercising the selected driver binding and the SDL
key-event path; it also consumed the round and reported two shots. These are
native integration checks, not new original-game observations or proof of
vehicle damage.


Static analysis of `0x4118a2..0x4118c5` and `0x412190..0x41241e` shows
that edge collision uses the projectile layer and previously recorded ground
height, then the surviving projectile queries faces at its new XY position.
The query uses the swept candidate list, selects the first containing face and
replaces it for each subsequent containing face below the projectile, updates
its layer and ground height, and destroys it when below that surface. When no
face contains it, the heightfield is queried instead. The new native query
reuses the existing collision-grid, triangle and height-interpolation code;
Laser now starts on original layer zero and updates layer and height after edge
processing. Synthetic tests cover overlapping layers and fallback. The world-41
asset regression also checks the original projectile ground height 0, layer 0
and lifetime at each observed tick through 544. Other original terrain layers,
airborne launch, slot reuse and comparisons beyond this flat run remain open.

The original vehicle-intersection call at `0x4118f8` precedes its owner and
per-target mask checks. `0x40a680` first rejects inactive vehicles and tests the
current projectile endpoint against the vehicle up-plane in `[0, 0.05]`.
It then scales the segment along the vehicle heading by field `+0x7e4`, scales
the perpendicular component by `1/1.3`, and tests the closest point against
radius `+0x7e0`. The native standalone contact predicate follows this geometry;
its impact-vector output, rounding and runtime behavior are not yet compared.
`0x40ef00` subtracts the damage argument and records the source unless byte
`+0xb8c` blocks damage strictly between 15 and 1000; a block clears that byte.
Destruction is checked against health strictly below zero. These are static
findings, not yet evidence that an actual native hit or scoring event matches.


Prepared original run `20261203T143452Z-1537480` bought and fired the Laser,
then moved the first car in XY into the two projectiles immediately before tick
520. The shim changed neither shot nor health. Both hits were processed in
that update: health went from 60 to 20, source attribution changed from -1 to
0, both shots became inactive, and score remained 0. This confirms a prepared
self-hit, not a natural encounter or opponent scoring. The native contact
predicate accepts both recorded swept segments with the recorded car pose and
model ellipse. A canonical-asset regression runs the native projectile pool
through the same prepared pose, reproducing health 60 to 20 and removal of
both shots. Native solo gameplay now applies this unshielded self-hit path.
Shield handling, hit effects, source bookkeeping, other participants and
Deathmatch scoring from actual opponent combat remain unimplemented.

Prepared original run `20261203T143950Z-1544380` repeated that self-hit while
setting protection byte `+0xb8c` to 1 immediately before tick 520. The two
shots disappeared; health changed from 60 to 40, the protection byte became 0,
and attribution became 0. A native asset regression reproduces the same
prepared state and result. Separate native tests cover the statically recovered
strict damage bounds (15 and 1000 do not consume protection). The original
run used an injected protection byte; it does not establish which purchased
item enables it or cover natural pickup/refill behavior.

The native Laser world additionally accepts explicit extra test targets and
emits bounded per-update hit records with attacker, victim, blocked status and
whether health crossed below zero. A test-only second target placed into the
captured trajectory takes two hits (30 to -10) and produces two attacker-0,
victim-1 events. This fixture is a native adaptation for offline verification:
no second participant is added to ordinary gameplay and the test does not
establish the original multiplayer attribution, score, destruction or result
sequence. Events are not yet connected to Fun scoring.

Run `20261203T144311Z-1548826` selected a compatible car, bought Laser and
Active armor in the original garage, and then prepared the same self-hit
without injecting the protection byte. The isolated garage capture at 106 s
shows the Active armor installed. At tick 520 both shots disappeared and health
fell from 100 to 80. Together with the separately prepared protection-byte run,
this supports interpreting the purchased item as one protection charge; this
run did not record the byte itself or individual damage calls. The native
loadout now initializes one charge for installed Active armor, which Ammo Up
can refill using the previously recovered special-capacity copy. Whether an
original natural Ammo Up contact restores this specific purchased item remains
unobserved.

A native isolated frontend smoke selected the compatible car, bought Laser and
Active armor, entered world 41 and confirmed one ammunition unit and one
protection charge before firing. The test checks wiring, not visual fidelity
or the original purchased-item byte directly.

The coordinator path `0x4118a7..0x4118ca` skips the ground query if an edge
marks a projectile for removal, but still enters participant collision tests.
The native Laser loop now preserves that ordering; a simultaneous edge and
vehicle contact has not been observed in the original runtime.

Isolated original Deathmatch run `20261203T144930Z-1557341` used a separate
Wine prefix and two synthetic pilots. Participant 0 purchased and fired the
Laser; at tick 520 the shim placed participant 1 in its path and prepared its
health to 30. The original processed both hits: participant 1 health became
-10, attribution became 0 and its active byte became 0, while participant 0
score became 1 and its health remained 60. At tick 640 the target became active
with health 60 and attribution -1; the attacker score stayed 1. No projectile
ownership or score was injected. This is a prepared combat event, not naturally
driven multiplayer. The native canonical-asset test composes the projectile
world, explicit second test target, validated elimination call and vehicle
lifecycle: it matches the same health, score and 120-tick respawn sequence.
The fixture supplies an eligible elimination and the target orientation; broader
attribution guards, naturally driven hits, other weapons and live multiplayer
remain unverified. Ordinary native gameplay still has one participant and does
not automatically add this test target.

The native loop now records the last unblocked projectile source, processes
projectiles and pickups before the destruction pass, and clears the source on
respawn. The bounded two-participant test uses the same attribution component
and supplies `eligible=true` for the observed prepared elimination. Normal solo
play supplies `eligible=false`: the remaining coordinator eligibility guards
are not fully modeled, and no additional participant is silently created. Thus
this change does not claim automatic multiplayer scoring in ordinary play.


Original run `20261203T145635Z-1567983` bought the standard machine gun
(weapon ID 0) and held front slot 1. Its initial ammunition was 10 and fell
at ticks 504, 528, 552, 576 and 600, confirming 24-update spacing; the
captured slot interval at `+0x920` was 24. The first
projectile at tick 504 was `(5.48264647, -2.27499962, 0.04)` with direction
approximately `(0, 1, 0)` and speed 9; at tick 510 its Y was -1.82499933.
Original owner-immunity byte was 1 at tick 504 and 0 at tick 505. A native
world-41 asset regression matches the sampled shot positions, immunity, count
and ammunition through tick 528. ID-0 damage 6 is supported by the original
definition and static call path; the prepared hit below adds runtime evidence. The
shared native front-projectile world now supports IDs 0 and 4; its projectile
art, sound, moving-target behavior and other weapon IDs remain incomplete.

Prepared original run `20261203T150145Z-1575284` moved the firing car into a
single machine-gun projectile at tick 520 without modifying health or the
projectile. Health fell from 60 to 54, attribution became 0 and the projectile
was removed. The native world-41 regression reproduces the prepared pose,
health change and removal. This establishes an unshielded self-hit only; it
is not a natural encounter or a complete damage and attribution comparison.

Prepared two-pilot score-limit run `20261203T150230Z-1576807` set the
attacker score to 9 of the configured limit 10 and prepared a victim at 30
health in the Laser path. The real hit raised score to 10 at tick 520. At that
post-update snapshot the finished count remained 0 and the finish timer was
600; at tick 521 they became 2 and 599, and at tick 1119 the timer was 1.
The following update left the race loop. A capture at 150 seconds shows the
original `Race results` screen with rank, player, opponent columns, total and
an `Ok` button. Its displayed kill total reflects the actual prepared duel,
not the injected prior score of 9. The native session now models a 600-update
runout, allows existing projectile/object updates during it and sets its
vehicle finish lock. Its current result dialog and downstream return are still
not equivalent to the observed screen. This comparison covers one prepared
score-limited Deathmatch; minute limits and solo result transitions remain open.

Prepared solo Capture the Flag run `20261203T150808Z-1584350` set the
score to 9 of 10 and placed the car on the objective before the original
contact logic. Score became 10 at tick 500; at tick 501 the finished count
was 1 and timer 599, with timer 1 at tick 1099. The following update left
the race loop. Captures at 110 and 123 seconds show gameplay before and after
the prepared score; the later capture was black. A timed confirmation click
was sent while the race was still running, so this run does not establish
the results screen or its return route.

Sequential prepared solo CTF run `20261203T151515Z-1597566` repeated the
score-limit event and the 600-update runout. At 155 and 180 seconds the
results table showed `Rank`, `Player`, `Points` and `Alpha` with 10 points.
The click at 190 seconds on the private X server led to `Overall Rating` at
205 seconds, with `Ranking after 1 races`, Alpha and 10 points. This observed
flag-mode table differs from the observed Deathmatch elimination matrix. The
second `Ok` and the eventual frontend destination have not been captured.
Native solo CTF now hands its actual score to these two frontend screens; the
post-rating destination was subsequently verified in the direct-score run below. Keep and solo Deathmatch results
remain unverified. The setup injected a near-limit score and contact, rather
than producing ten natural captures.

Repeat run `20261203T152153Z-1607827` prepared score 9 and flag contact,
but the position did not produce a crossing: the score remained 9 and the
finish timer never started through the last recorded tick. Its scheduled
clicks at 190 and 215 seconds were therefore still in the race and give no
evidence about either results-screen return.

The solo original frame in run `20261203T152153Z-1607827` shows the PTS
label and score in the upper right, a minimap in the upper left and the health
strip at the bottom while the prepared score is 9. The native Fun HUD now
uses the canonical PTS and digit sprites, course minimap and health-strip
resources. The score placement is fitted to this frame; negative-score sign,
minutes-limit timer placement, multiplayer rank and other Fun indicators have not been
compared. The former text diagnostic is no longer part of the normal HUD; its opt-in
`MCR_DEBUG_FUN_HUD` overlay may be obscured by the status strip.

The natural one-player timed CTF run `20261203T220043Z-2251691` also shows a
green `1ST` at the top of the gameplay frame captured at 240 seconds. On
executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
the non-Time-Trial branch of `FUN_0043c390` (RVA `0x3c390`),
`0x43c5a0..0x43c625`, uses the ranking index to select an ordinal sprite,
digit and RGB565 colour. `FUN_0043ab10` loads the ordinal table starting with
DAT 219 at `0x43ad50`; digit 1 is DAT 199. For the observed first-place case
the captured HUD structure supplies colour `0x67ec`. The native solo Fun HUD
draws digit 1 right-aligned at x=160, y=0 and suffix 219 at x=160, y=9.
The captured original frame SHA-256 is
`3845dac92485aef1fa1d044fc85ff5f702c55e072b57652263ad3c2d54a490d1`;
the native Capture smoke frame SHA-256 is
`68213b19f156d98890008c632ecc8bb26629e63e1f1574b80bf57f56c13df616`.
In region x=130..189, y=0..39, a green-pixel threshold (`g > 170` and
`g > 1.6*r`, `g > 1.6*b`) finds 419 original pixels, 418 native pixels,
418 shared, and identical visible bounds `(141,1)..(181,34)`. This is one
thresholded overlay comparison with different background and capture times,
not full-frame or multiplayer ranking parity. The REA/Ghidra analysis attempt
failed with a temporary-directory disk-quota error; the static addresses above
were checked directly with `objdump` and the existing HUD dump.

In directly score-prepared solo CTF run `20261203T152740Z-1618857`, the
shim set score to the limit before the original update; the prepared contact
raised it to 11. Capture at 175 seconds showed results and the 190-second
click led to `Overall Rating`, captured at 205 seconds. The 215-second click
on that screen led to the Fun course selector at 230 seconds. These are UI
flow observations from a deliberately prepared score, not ten natural
captures. Native solo CTF now follows this observed three-screen return.

In isolated solo Keep the Flag run `20261203T154140Z-1647850`, a synthetic
profile and the research shim set the score directly to the configured limit
100 before an original update. The original finish timer ran; captures at
175, 205 and 230 seconds showed `Race results` with Alpha/100, then `Overall
Rating` with Alpha/100, then the Fun course selector after the two scheduled
`Ok` clicks. The score was prepared; this does not demonstrate natural Keep
scoring. The same native flag-mode result path now serves solo Keep and CTF.

### Deathmatch results matrix and self-destruction

Static follow-up on the original destruction path: after the event-1 score
call for a non-self source, `0x4205dc..0x4205ef` increments a dword at the
attributed car base plus `0xb38 + 4 * victim_index`; this increment is also
reached when source equals victim. It is guarded by the preceding nonnegative
source check, `car+0xac4 < car+0xac8`, and zero byte at `car+0xad3`
(`0x4205a2..0x4205ba`). The calculation and guards are directly visible in
the canonical instructions, but the connection to each results-table cell
and the behavior of self-destruction have not yet been traced at runtime.
Do not derive the table from Fun score or assume every death increments it.

Isolated solo Deathmatch run `20261203T172954Z-1811809` set the source score
directly to its limit 10 before the original coordinator update, without a
prepared flag position or a combat event. The 175-second `Race results`
capture showed Alpha, a self matrix cell of 0 and Total 0. The first `Ok`
led to `Overall Rating`, showing Alpha with 10, and the second returned to
the Fun course selector. Thus this run distinguishes the results matrix
from the overall rating score; it does not establish natural scoring or how
self-destruction changes the matrix.

In isolated solo Deathmatch run `20261203T173535Z-1820515`,
`FUN_PREPARE_SELF_DESTRUCTION=1` set the car health to -1 and attribution to
itself before tick 400. The original coordinator changed the raw self matrix
entry from 0 to 1 while score remained 0; the post-update row had lap fields
-1 and 0, finish-lock 0 and active 0. A separate score preparation set score
to 10 at tick 499 so the UI could be observed. The result capture at 155
seconds displayed the diagonal cell as -1 and Total as -1. These observations
confirm presentation and the original destruction handler for that prepared
state, not a naturally delivered self-hit or all destruction guards.

In headless original run `20261205T135027Z-246364`, the research-only
`FUN_PREPARE_SELF_DESTRUCTION=5` set health -1 and source 0 before the
coordinator update at tick 100, without changing countdown, lap fields, finish
lock or the matrix. At tick 99, `fun_state.bin` records countdown stage 0,
health 60 and source -1. At tick 100 the post-update row records countdown 0,
health -1 and source 0; `fun_self_matrix.bin` records the diagonal as 1,
lap fields -1/0, finish lock 0, active 0 and score 0. Thus this prepared
pre-green destruction is recorded; a green-light guard would reject it
incorrectly. At tick 220 the car is active with health 60 and source -1.
The native self-result guard now omits the green check; a native regression
exercises the pre-green case and finish-lock guard. Original alternate lap
values, natural pre-green destruction and opponent events remain unverified.

The 550 nine-word `fun_self_matrix.bin` rows have SHA-256
`8097586c6fce1e4b8a80c4296cb3a19a94aef3e3b4f93ca74f6ecb0713f7a70c`;
the 650 rows in `fun_state.bin` have SHA-256
`d8721588a0e3f786fe2c576625da8c23b3bd01c05a02648370063b198cbecb39`.
The shim SHA-256 was
`c3c32b9a0f53c557b22c4dfca2a99e12e7a21dc5621cf525b5f46284c8c6a728`.
The isolated smoke passed, the shim verified canonical hooks, the runner
exited 0 and post-run mounted/repository EXE/DAT hashes matched. The compact
capture is ignored under `analysis/raw/qa-harness/mcr12-countdown-destruction/qa-io/`;
it uses the same runner route as the destruction cleanup probe above, with
`FUN_PREPARE_SELF_DESTRUCTION=5` in the configuration.

Native sessions now retain a separate attacker/victim destruction matrix;
validated non-self events also update Deathmatch score, while self events
record only the diagonal. The ordinary single-player loop accepts a self-hit
source before or after green while finish lock is clear. Its original
lap-field eligibility is not yet modeled, so
behavior after other lap or destruction states remains an open comparison.
Solo Deathmatch results display the negated self cell and its total; overall
rating shows the actual Fun score. Two-participant verification remains a
bounded simulation fixture, not ordinary local multiplayer gameplay.

Static RNG seed follow-up: in the pinned executable, `0x41917c` calls IAT
`0x45c088`, identified by the PE import table as `KERNEL32.GetTickCount`, and
pushes its return value. When frontend byte `+0x3024` is zero the branch at
`0x41918b` reaches `0x44ebf0` at `0x4191a7`; that routine resets the RNG
call counter and advances the supplied seed once into global `0x46f1ec`.
The alternate branch routes through `0x433c50`. Both flag selection
(`0x42308d`) and refill placement call the shared generator `0x44ec20`. This
static path by itself did not establish that an offline route takes the branch
or the ordering of intervening draws; the isolated traces below establish
bounded examples. The native initial-pickup and flag systems now share one
generator, while platform clock source and epoch parity remain open.

Original isolated CTF run `20261203T175421Z-1851258`, with opt-in
`FUN_RNG_TRACE=1`, observed the conditional seed call `0x4191a7` with
`GetTickCount` value 663369842 and resulting RNG state `0xe9dc3d6d`. The
flag draw at `0x42308d` started from `0xab2edec1` at counter 132, returned
3592 and left state `0x0e084680` at counter 133. The first post-update
snapshot had world 41, variant 1, 509 candidates, face 374 and objective
`(4.6875, -6.09375, 0)`. The draw scales to candidate index 55. This
confirms that this offline run took the tick-count seed path and that 132
other generator calls intervened before this flag draw; it does not identify
all their purposes. No replacement-item call was reached in this run.

In isolated CTF run `20261203T175847Z-1858658`, the expanded RNG call-site
trace captured the conditional `GetTickCount` seed 663613942, producing
state `0x13a420e1`. The original then made 32 groups of four draws at the
initial-placement sites `0x421b78/99/b6/d3`, counters 0 through 127, with
no unrecorded draw between them. Its first post-update object pool held 11
active definition-9 objects, 11 definition-10 objects, three definition-12
world objects and one flag. The flag call was the next draw, counter 128,
state `0x6e259f61` to `0x922e84a0`, value 4654; the snapshot had 509
candidates, face 233 and flag `(-0.9375, -5.15625, 0)`. Thus 32 sampled
candidates produced 22 initial pickups in this run; the difference is
consistent with retries, not a direct per-attempt rejection trace.

World-42 CTF run `20261204T061450Z-2859540` captured the seed argument
`707727802`, post-seed state `0x377cd195`, the participant pose and all 132
pickup draws before the flag call. The object-pool snapshot contains 14
definition-9 and 14 definition-10 initial pickups; their ordered positions
match native `initial_fun_pickups` within 0.001 when seeded from the observed
state and participant pose. The native stream reaches `0x0db24f69`, then the
flag draw returns `8802` and publishes face 9, grid `(38,24)`, at
`(2.8125, -3.75, 0)`, matching the original snapshot. This is one complete
seed-to-first-flag CTF initialization on world 42; it does not generalize
across modes or tracks, or verify later placement retries. See
[world-42 candidate and RNG evidence](MCR-12-FUN-CANDIDATE-LIST.md).

Definition 9 maps to interaction kind 21. Its branch at `0x410034..
0x410081` emits event 4, clears car byte `+0xa14`, restores health from
`+0x904` to `+0x908`, deactivates the object and increments replacement
counter `+0x58d8`. In prepared run `20261203T181114Z-1879322`, the shim set
health to 20 and placed the car on a definition-9 object before tick 500.
The post-update snapshot had health 60 (the configured maximum); the RNG
trace then captured one four-draw replacement. The source preparation is
not a naturally driven pickup. The definition-9 visual lookup is effect 121
in DAT 357, a one-frame 28x15 BM15 bank at relative offset 703254.

The retained `fun-armor-original-retry/fun_rng_calls.bin` (SHA-256
`181ffdd49e7f451a5ce548c71884876de6cb023afb6b102d841eac8e9c9f59fc`)
records replacement call sites `0x422e56`, `0x422e77`, `0x422e94`, and
`0x422eb1`, advancing state `0xb92e4cfb` to `0x763eec2f` in four draws.
Tick-500 telemetry records the prepared car at `(-3.618713855743408,
6.09438943862915, 0)`. The canonical world-41 asset regression now supplies
that pose and pre-state to `place_fun_refill` and reaches the recorded final
state without a retry. The pool snapshot is from race entry, so this does not
compare the replacement's resulting XYZ or establish natural collection.

Native world-41 asset regression now replays the observed post-seed state
`0x13a420e1`, reproduces all 22 initial pickup XY positions and their
definition order within 0.001, reaches RNG state `0x6e259f61`, then shares
the next draw with flag placement and matches face 233 and `(-0.9375,
-5.15625, 0)`. Native initial pickup placement and the flag now share a
single generator; the app seeds it from a monotonic millisecond clock and
advances once, while QA may supply a deterministic seed. The original uses
`GetTickCount`; platform clock epochs, other modes, tracks, random consumers,
retry exhaustion, floating-point and spawn ordering still need comparison.
The native repair object restores health and uses effect 121 and the `Armor
up!` banner; original byte `+0xa14` and event/sound details remain open.

The 115-second capture of prepared repair run
`20261203T181114Z-1879322` visibly shows `Armor up!` after the health
restoration. The native prepared contact capture also shows that banner.
Timing, color, priority against other messages and sound remain unverified.

Static original definition rows map repair pickup 9 to sound resource 420
and ammunition pickup 10 to 419; their contact branches reach the common
positional enqueue at `0x4100dc..0x4100f5`. The native contact callback
now requests those resources using the existing race audio backend. Prepared
native repair and ammunition-contact smoke scenarios verify the respective
420/419 event requests, health/ammunition restoration and on-screen banners.
Audio timing, attenuation and audible similarity were not instrumentally
compared.

The pinned executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
also requests positional sound 423 in `FUN_00422e00` (RVA `0x22e00`):
the object creation call at `0x422fcf` must succeed, and the effect creation
call at `0x423017` must return nonnegative before `0x42302c..0x423047`
enqueues 423 at the sampled XY. The native replacement path now reports each
successfully created placement and requests sound 423 at its XY; prepared
repair and Ammo Up frontend smokes check that event after collection. The
native path does not model the original effect allocator's failure guard, so
its failure case, event timing, attenuation and audible equivalence remain
unverified. Initial placements use a different path and do not emit this
replacement event.

### Ammo Up reload and weapon scope

MCR-12 includes Ammo Up/reload and actual weapon behavior in its acceptance
scope. This evidence establishes the reload routine only; the existing partial
Laser and machine-gun code does not establish firing, hit, damage or
attribution parity.

A fresh Ghidra 12.2 headless analysis of the canonical executable
(SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`)
confirms the reload handler at `FUN_0040ed20`: it visits three 24-byte
front records beginning at vehicle offset `+0x914` and stores the
32-bit product of each record's first two words in its third word. It also
stores the product of `+0x95c` and `+0x960` at `+0x964`,
copies `+0x974` to `+0x978`, and copies byte `+0xb09` to
`+0xb8c`.

In `FUN_0040fcd0`, interaction kind 22 invokes `FUN_0040eb50` with
event 5, calls `FUN_0040ed20`, deactivates the contacted object and
increments manager counter `+0x58dc`. Definition 10 maps to interaction
kind 22 in the existing definition-table analysis. This static path confirms
the Ammo Up reload assignments without requiring weapon projectile modeling.

The native smoke now buys a level-one Laser and fires through the native
trigger/projectile path; its log records ammunition changing from 1 to 0 with
two projectiles. The fixture then prepares only car position at a definition-10
pickup. The native contact path restores ammunition from 0 to 1 and requests
sound event 419. This verifies native firing-to-pickup integration, while
collection remains position-prepared. The original isolated run independently
records a consumed Laser round restored by the original Ammo Up contact path.

### 2026-12-04 follow-up: ID-2 Plasma boundary path

Captured weapon-definition row 2 and the pinned x86 projectile routines support
a straight one-projectile path with 30 damage and an edge-reflection flag. The
native world now implements that bounded branch and tests it against a
synthetic vertical edge; a native garage smoke buys Plasma and fires one shot.
The capture has lifetime factor `4.0f` at definition `+0x1c`; instructions at
`0x41165e..0x4116a8` multiply it by manager rate `+0x60bc` and store the
converted value. The 120-update rate is derived separately from the original
Laser run `20261203T140427Z-1497136`, where a speed-6 shot moved 0.30 units over
six updates. That gives a 480-tick initial lifetime. The native projectile
definition and six-update test now use 480 and 474 ticks, respectively.
A later original Plasma shot and direction change match four native world-41
samples; the edge identity and broader runtime parity remain open. Full field values, instruction Evidence IDs, implementation
details and remaining gaps are in [Plasma edge evidence](FUN-PLASMA-EDGE.md).

### 2026-12-04 follow-up: ID-3 Missile launch and acceleration

The captured ID-3 row selects one zero-spread, non-homing shot with damage 40,
maximum speed 7.5 and acceleration 10. Static instructions trace its initial
speed input to the horizontal forward-vector magnitude plus one, then apply
acceleration and the speed cap at the 120 Hz projectile-manager rate. Native
tests cover the launch direction, speed/lifetime updates and cap. No original
Missile shot, trajectory or impact has been captured. See
[Missile acceleration evidence](FUN-MISSILE-ACCELERATION.md).

## Captured definition triage for unsupported front weapons (2026-12-04)

The canonical executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The previously captured nine 56-byte rows in ignored run
`20261204T184019Z-3383916/qa-io/fun_weapon_defs.bin` identify useful next
comparisons, not complete implementations:

| ID | Speed | Acceleration | Damage | Count | Spread | Flags +4/+5/+6/+7 | Lifetime input |
| --- | ---: | ---: | ---: | ---: | ---: | --- | ---: |
| 1 | 4.5 | 4.5 | 40 | 1 | 0 | 0/1/1/1 | 0 |
| 5 | 4 | 5 | 20 | 6 | 0.2 | 0/1/0/1 | 0 |
| 6 | 7 | 10 | 10 | 1 | 0 | 0/1/0/1 | 0 |
| 7 | 7 | 5 | 100 | 1 | 0 | 1/1/0/1 | 6 |

REA/Ghidra 12.2 pseudocode for `FUN_00411b40` (RVA `0x11b40`, retained
session Evidence `ev_d715a24e34ab474310dc1df5053171428a595a0f8f198a02670112442231e988`)
suggests that row byte +6 gates participant selection and steering before
acceleration and movement. The canonical x86 instructions at
`0x411b54..0x411b6a` load the projectile's signed weapon ID, index a 0x38-byte
row, test byte +6, and skip the branch when it is zero. Therefore captured ID 1
enters this branch, while IDs 5–7 skip it. The decompiler's target-selection
logic remains a hypothesis until its instructions and runtime behavior are
compared. The later bounded ID-5 and ID-6 observations below supersede those
earlier gaps. The later bounded ID-7 capture below covers one launch and
reflection; the bounded ID-1 analysis below distinguishes static steering
from the original solo launch observation.

### ID 1 homing missile: static target selection and solo launch

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00411b40` (RVA `0x11b40`) checks the row's `+6` homing byte at
`0x411b54..0x411b6a`. At `0x411be2..0x411c67` it walks participants in
index order, excludes the owner and inactive cars, and retains the closest
candidate with nonnegative forward dot product. `0x411c6d..0x411d36`
computes the heading and target angles, wraps their difference and limits
turn magnitude to `0.6283184885978699F * speed / 120`, before the
acceleration and position updates. Float constants were checked in the PE;
the retained REA dossier `ev_623fa9689596afa4dd622e1c3ce667dcefb89a8a70d366b01b31f217a9a81ec1`
was treated as a hypothesis and checked against the x86 instructions.
The portable implementation follows this bounded path for explicit native
targets; tests cover nearest forward target, inactive/rearward exclusion and
turn rate. Exact x87 boundary behavior remains unverified against the original.

Isolated run `20261205T182227Z-431055` prepared front slot ID 1, one round
and interval -1 before tick 499, then used scripted front-1 input. With one
participant there was no eligible target. At ticks 504–510 the original
projectile remained pointed forward, speed rose from 1.0375000 to 1.2625002,
and lifetime fell from 32766 to 32760. A native fixture matches its XY,
direction, speed and lifetime at all seven samples within `1e-5` (direction
within `1e-6`). This prepared solo observation does not establish original
target acquisition, pursuit, impact or a natural garage purchase.

The `fun_projectile_trace.bin` SHA-256 is
`7483cc119451dd419042061f6eb6a5b24280f014b5b00cf13585cf8d4e7d996b`,
and the shim SHA-256 is
`4972910bd9d6e726c69ef5059202265d0722ed9f3de71d43d421acc78d3a39a4`.
Isolation smoke passed, the runner exited 0 and post-run repository/mounted
EXE/DAT hashes matched. Ignored compact traces are under
`analysis/raw/qa-harness/mcr12-homing-solo/qa-io/`. Reproduce using the
prepared Swarmer runner route below with `FUN_PREPARE_HOMING=1` in place of
`FUN_PREPARE_SWARMER=1`.

The native synthetic-profile frontend smoke `LIBGL_ALWAYS_SOFTWARE=1
xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture
--homing-fixture --track-count 1` selected compatible model 4, bought ID 1
and fired one projectile at tick 400; it exited 0. This verifies the native
garage path, not an original purchase.

In isolated run `20261205T201519Z-530399`, the research shim used the verified
call site `0x4117ff` (RVA `0x117ff`) to substitute a private four-participant
array only while calling the original `FUN_00411b40`, restoring the manager's
pointer and count immediately afterward. The prepared owner remained at
`(5.482646469201176, -2.4392135366797447)`; active synthetic targets 1, 2 and
3 were at `(5.1, -1.2)`, `(5.8, -1.8)` and `(5.48, -3.0)`, respectively.
The nearer forward target is to the right; target 1 is farther forward and to
the left, and target 3 is behind. Original post-call direction at ticks 504
and 510 was `(0.005235920, 0.999986291)` and `(0.040763915, 0.999168813)`;
post-call XY at tick 510 was `(5.484208107, -2.282938719)`. The native world
fixture matches original XY and speed within `1e-5` and direction within
`1e-6` at all seven ticks 504–510. This is one injected geometry with a
prepared weapon, not a natural multiplayer match, moving-target or impact
reference; tie cases, pursuit, original collision and x87 boundaries remain
open.

The 420-byte `fun_homing_target.bin` SHA-256 is
`52315e228f88d8c39b6c066194876f196074b9ce2aefab103b06ac3875378225`;
the shim SHA-256 is
`37a4882c99bd2667728b35fd342068a28898f765b52c1dbb637779c3424cbf4b`.
The headless smoke passed, the runner exited 0, and the post-run EXE/DAT
hashes matched. The ignored trace and configuration are under
`analysis/raw/qa-harness/mcr12-homing-target/qa-io/` and
`analysis/raw/qa-harness/mcr12-homing-target/config.txt`. Reproduce the solo
prepared runner route with `FUN_HOMING_TARGET_PROBE=1` added; the trace
layout and fixture limitations are documented in `docs/QA-HARNESS.md`.

### ID 7 Quantumtorpedo prepared launch and reflection

The canonical executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The initialized ID-7 row has speed limit 7, acceleration 5, damage 100,
one projectile, zero spread, six seconds of lifetime, reflection byte `+4`
set and vehicle-removal byte `+7` set. The instructions at
`0x41165e..0x4116a6` (RVA `0x1165e..0x116a6`) multiply a nonzero
lifetime input by manager rate; with rate 120 this initializes 720 updates.

Isolated run `20261205T175159Z-394903` used `FUN_PREPARE_QUANTUM=1` to set
front slot ID 7, one round and interval -1 before tick 499, followed by a
scripted front-1 press. It did not prepare projectile geometry or speed.
At tick 504 the original shot has XY `(5.482646465,-2.341319084)`, direction
approximately `(0,1)`, speed `1.041666627` and lifetime 719. At tick 591 it
is at `(5.482646465,-0.256943524)` and still points forward; at tick 592 it
has changed direction to `(-0.882728636,0.469883054)` and remains active.
The canonical-world native regression matches XY, direction, speed and
lifetime at ticks 504, 510, 591, 592 and 593 within `2e-5`; it does not
assert Z, which the original reports as 0.03 at the later samples.
This is a prepared stationary launch and one observed direction change,
not proof of original garage purchase, selected edge identity, moving launch,
complete lifetime, natural/opponent impact, audio or visual parity. The
prepared self-impact comparison is separate.

Follow-up isolated run `20261205T180507Z-410498` prepared the slot as above,
then `FUN_PREPARE_PROJECTILE_HIT=4` moved the shooter XY into its own shot's
path before tick 520. It did not prepare health, source or projectile state.
The original post-update state changed from health 60/source -1 at tick 519
to health -40/source 0 at tick 520, while projectile count fell from 1 to 0.
A native prepared self-hit fixture matches those outcomes and the single
accepted hit. This is not a natural or opponent impact. The captured
`fun_state.bin` SHA-256 is
`20e60eed0d80ab839076726ca6aaa9d1a2dd143caef38d216fba9d0c447b3308`;
the projectile trace SHA-256 is
`af872e214714eb6c7894a2cfda73b1b0c458e5c6a381c76052d1d241d25a0085`.
The isolation smoke passed, the runner exited 0, and mounted and repository
EXE/DAT hashes matched after the run. Local ignored traces are under
`analysis/raw/qa-harness/mcr12-quantum-impact/qa-io/`.

The native frontend smoke `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3
analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --quantum-fixture
--track-count 1` selected compatible model 5, bought Quantumtorpedo with a
synthetic profile and fired one projectile at tick 400 with ammunition 0.
It exited 0 and verifies the native route, not an original garage purchase.

The compact `fun_projectile_trace.bin` SHA-256 is
`eb96dad377eece354b15c7a49751025b003f91b4f125a3b3d2ae9ec3530e869c`;
the original tick-504 and tick-510 manager snapshots hash to
`2219839f9eb495ce037926acbbcd91418f2145c762e4ae5101a9b0ceef532883` and
`681faeccfe30ccb81b1d9a359f3fc3752f0b05c0abd8b5db7af70607d148b3f0`.
The shim SHA-256 is
`3fd0fb22ca01e1825f0f1191dfe4ca59fdcaaf968559e4cbdc4ea8bc3769f7d7`.
Isolation smoke passed, the runner exited 0, and repository/mounted EXE and
DAT hashes matched after the run. Local ignored traces are in
`analysis/raw/qa-harness/mcr12-quantum-prepared/qa-io/`. The runner route and
timings are the same as the prepared Swarmer capture below, with
`FUN_PREPARE_QUANTUM=1` replacing `FUN_PREPARE_SWARMER=1`.

### ID 5 Swarmer prepared launch

The initialized row from the canonical executable (SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`)
has count 6, spread 0.2, acceleration 5, speed limit 4, damage 20,
impact parameter 0.2, zero lifetime input, edge-reflection byte 0 and
vehicle-removal byte 1. Its byte `+0x30` is 1. In `FUN_00411390`
(RVA `0x11390`), `0x41148f..0x4114c0` selects the nonzero branch;
`0x41150a..0x41158d` uses the common muzzle origin and normalizes each
spread-adjusted direction. The retained REA/Ghidra dossier
`ev_66fda5a73c2dcb70a5e9fa2cd5dd2b8e7d853ddff7ca6008799edf4463e48142`
is a reading aid; the x86 and the captured row establish this bounded path.

Isolated original run `20261205T172021Z-356606` prepared front slot 1 with
weapon ID 5, one round and interval -1 immediately before tick 499; it did
not prepare projectile position, direction or speed. Scripted front-1 input
caused the original to produce six projectiles at tick 504. Their X direction
components were approximately `[-0.099504, -0.059892, -0.019996, 0.019996,
0.059892, 0.099504]`; all had speed 1.0416666 and lifetime 32766. At tick
510 all six remained, with speed 1.2916664 and lifetime 32760. Native tests
compare all six positions and directions at both ticks within `1e-5` and
`1e-6` respectively, plus speed and lifetime. The existing first-slot native
world now supports ID 5 and consumes one round per six-projectile shot.
The setup is synthetic and stationary: original garage purchase, moving launch,
edge/ground behavior, audio and rendering remain unverified. The prepared
impact comparison below is separate.

Follow-up original run `20261205T173608Z-375353` again prepared the front
slot, one round and interval, then `FUN_PREPARE_PROJECTILE_HIT=1` moved the
shooter XY relative to the first projectile before tick 520; it did not set
health, attribution or projectile state. The post-update state changes from
health 60/source -1 at tick 519 to health -60/source 0 at tick 520 while
projectile count changes from 6 to 0. A native prepared self-hit fixture uses
the same relative position and matches health, six accepted hits, projectile
removal and source. The original trace observes the aggregate change, not
each intermediate hit, and this does not verify natural or opponent impacts.
The original `fun_state.bin` SHA-256 is
`20f7baf7b63f8a9896360bbbf5d39f916dfafbd54c9390791363a1bf03a1f95c`;
the projectile trace SHA-256 is
`eba6aa1ff4f89231c809ad5a74ff992b6f33989940234873be8ca68c688d0da7`.
The isolation smoke passed, the runner exited 0 and post-run canonical
EXE/DAT checks matched. Raw traces remain under ignored
`analysis/raw/qa-harness/mcr12-swarmer-impact/qa-io/`.

The native frontend smoke `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3
analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --swarmer-fixture
--track-count 1` selected compatible model 3, bought Swarmer using a synthetic
profile, fired at tick 400 and reported ammunition 0 and six projectiles.
The first smoke attempt ended with signal 143 before completing; the isolated
repeat exited 0. This verifies the native route, not an original purchase.

The `fun_weapon_defs.bin` hash is
`b74d1164f0b0e65dc8c57fb6a8c983455d04423aa9829c15e24f89c60337daff`;
`fun_projectile_504.bin` and `fun_projectile_510.bin` hashes are
`ee92d87d9c87ec27323d4013551be7be7b11713e473e12d0814f08e40389187e` and
`6504344f809e9126b6bbd2e76096734d447b6a4b4b95a8c36f3f0d5842548597`.
The QA shim hash is
`f07dce34654f2a2344b9ceb7e3fb47ed19526d145a7d7336fb785177cd66adf6`.
The isolation smoke passed, the original runner exited 0, and mounted and
repository EXE/DAT hashes matched afterward. The ignored compact captures are
under `analysis/raw/qa-harness/mcr12-swarmer-prepared/qa-io/`.
To repeat, use the isolated runner route recorded in the shared destruction
section above, with `MODE=batch`, `FUN_TRACE=1`, `FUN_PREPARE_SWARMER=1`,
`ALLOW_FALSE_START=1`, `MAX_SIM_TICKS=650`, `MAX_TOTAL_STEPS=3000`,
`EXIT_ON_DONE=1` and `KEY=500:620:0x40` in the shim configuration. Build the
shim and pass its configuration and a fresh ignored QA output directory to
the runner; these inputs prepare the slot before the scripted press.

### ID 6 original stationary launch sample

Run `20261205T012541Z-3757185` used the isolated runner, canonical media and
`FUN_TRACE=1`, with a tick-indexed fire input at 500–620 and no prepared game
state. The garage capture `selected_retry.png` shows ID 6's display cell
mounted and labels it `EMP-Missile`; the description says it affects
electronics. That description does not establish the effect's mechanics.
The first intro click missed the window; subsequent clicks reached the verified
menu and garage. An initial car could not mount the item, so a different car
was bought before the captured launch. The runner ended with status 1 after
scripted isolated shutdown; post-run executable and DAT hashes matched the
read-only mounted and repository copies.

The ignored `fun_projectile_trace.bin` has 151 104-byte rows, SHA-256
`f8e19f0bba6b9c56d704cb86229553536e8962ec2be7c759ca2fa6e027e7b9a4`.
At tick 504 its active count is one and the record ID is 6. The sampled
positions and speeds through tick 510 equal the previously recorded ID-3
stationary launch values in [Missile evidence](FUN-MISSILE-ACCELERATION.md):
XY begins `(5.482646465, -2.340971947)`, and speed rises from `1.083333373`
to `1.583333611`. The shot is active through tick 569 and inactive at 570;
this capture lacks an edge-call trace and does not establish the removal cause.
The height changes by tick 511; XY launch agreement is not complete 3D parity.
Electronics effects, victim interaction, ammunition behavior and moving launches
remain unverified against original runtime.

### ID 6 impact investigation: static state path

On canonical SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_004117c0` (RVA `0x117c0`) invokes `FUN_0040ef00` at `0x41197f` after
contact. A nonzero return permits the call at `0x4119aa` to
`FUN_00412650` (RVA `0x12650`). REA/Ghidra pseudocode, Evidence
`ev_61625299f88e1bc1ece4c098d2765bfd7c4f9202a55e9345b2aba066752c4645`,
identifies a weapon-ID-6 case calling `FUN_0040e5a0` (RVA `0xe5a0`) for the
victim. The x86 jump table at `0x4128c4` maps ID 6 to `0x4127c2`, whose
call at `0x412807` reaches `FUN_0040e5a0`; this confirms the case and call
for the canonical executable.

The x86 at `0x40e612..0x40e691` checks vehicle byte `+0xb8c`. If clear, it
stores three times the value of `+0x8b8` in one indexed slot at `+0xa20` and
sets the corresponding bit at `+0xa1c`; its return indicates whether the prior
mask was zero. If the protection byte is set, the routine requests event
`0x1a0`, clears the byte and returns false. The x86 at `0x409600..0x40963f`
iterates six mask bits and corresponding counters, decrementing a positive
counter or clearing its bit when the counter is nonpositive. Instructions at
`0x4085c2..0x40861b` conditionally zero or negate fields `+0x898` and `+0x894`
for bits 0–3. The selection of the index, remaining bit consumers, timing,
interaction with the preceding damage guard and gameplay consequences require
further instruction and runtime evidence. These observations do not establish
a complete EMP implementation or impact parity.

The previously verified initialization in `FUN_00407ca0` sets `+0x8b8` to
120, so the three-times value written for this case is 360 updates. Existing
vehicle evidence identifies `+0x898` as smoothed throttle and `+0x894` as
smoothed steering. Therefore, within `FUN_00408590`, bits 0 and 1 respectively
zero and negate the throttle field, while bits 2 and 3 respectively negate
the steering field and set it to -1. This describes instruction effects, not
a complete input-to-motion or original impact comparison. The counter loop
checks positivity before decrementing and clears the bit on the next update
when the counter is already nonpositive; exact activation and call-order
boundaries still need an original trace.

The selection path at `0x40e5a6..0x40e612` calculates the low 16 bits of the
truncated x87 conversion of `(vehicle[+0x750] * 687.0 + vehicle[+0x740]) *
65536.0`, converts that unsigned value to float, divides by 65536.0f, stores
the float, multiplies by the captured float `3.9999001026153564`, and truncates
again through `0x451f30`. The helper temporarily selects x87 rounding toward
zero. For ordinary finite inputs in the helper's representable conversion
range, this selects index 0–3, without an RNG call in this selection path.
Boundary behavior, x87 extended precision, and any exceptional inputs require
separate comparison; do not replace them with an assumed random selection.

The isolated native `FunEmpState` transcribes the six-slot bit and counter
updates and the four observed field operations. `fun-mode-session` tests
activation with multiple bits, control ordering, and the zero-to-clear
boundary. It is integrated into the native vehicle step before surface throttle scaling
and after dynamics for counter aging; projectile hits do not activate it. REA
resolves both instruction ranges inside `FUN_00408590` (RVA `0x8590`). A native
physics fixture exercises control mutation and expiration; it is not an
original impact comparison. Selection, hit activation, and runtime call-order
boundaries remain open.

### Native ID 6 bounded implementation

The native front-weapon table now includes captured ID 6, and successful
vehicle contact applies damage 10 before the separate protection check and
temporary electronics state. The index uses the static low-word selection for
ordinary finite inputs and rejects values outside signed 64-bit conversion.
The native fixture exercises one prepared target, with and without protection;
it is not an original impact trace. Float/x87 boundary behavior, the original
impact side effects and event/audio/visual presentation remain unverified.
The stationary launch comparison above covers XY and speed at ticks 504–510,
not full trajectory or moving launches.

### Original EMP prepared self-hit and expiration

Run `20261205T014719Z-3789477` used the canonical executable and the isolated
headless runner. Its garage capture shows EMP-Missile mounted. The QA shim
`FUN_PREPARE_PROJECTILE_HIT=4` moved the shooter's XY into its own active
projectile path at tick 520; no EMP mask, counter or selection field was
prepared. This is a prepared self-hit, not an independently driven encounter.
A new opt-in `FUN_EMP_TRACE=1` reads post-step raw fields without writing them.
The 491-row, 68-byte-per-row ignored `fun_emp.bin` has SHA-256
`656f09c67b1141ae2700b840fc9a6201ae3e8792d18058486ae3016f71754491`.

At tick 519 health was 100, attribution -1 and mask 0. At tick 520 health was
90, attribution 0, mask 2 and slot-1 counter 360; tick 521 retained mask 2
and counter 359. At ticks 879, 880 and 881 that counter was 1, 0 and 0, with
masks 2, 2 and 0. Post-step tick 520 recorded `+0x750 =
-2.0510342851735343e-10` and `+0x740 = 0.39949778725014623`; the native
selection function maps these sampled values to slot 1, but the capture does
not prove those fields were unchanged at the exact selection call. Native unit
coverage checks the selected slot and the 360-to-zero-to-clear sequence.

The game was explicitly stopped after capture; the wrapper returned 1. Its
post-run executable and DAT hashes matched the canonical repository and
read-only media. The subsequent prepared shielded self-hit is described below;
other selected slots, exact selection-call inputs, movement response and
natural opponent hits remain unverified.

### Original EMP prepared self-hit with protection

Run `20261205T020004Z-3807181` used the canonical executable and headless
isolation. Its garage capture shows EMP-Missile mounted. The new research-only
`FUN_PREPARE_PROJECTILE_HIT=6` prepared shooter XY and byte `+0xb8c = 1` at
tick 520; it did not prepare health, attribution, EMP mask or counters. This is
an injected self-hit and synthetic protection, not a natural encounter or a
verified garage-protection transfer. The shim log records both preparations.
The ignored `fun_emp.bin` has SHA-256
`f87ffac3d35988aca6190ffeb61226d47f19e213b1ed34183aed1886c22c8715`.
At post-step tick 520, health changed from 100 to 90, attribution from -1 to 0,
protection was 0 and the EMP mask remained 0; the same state held through tick
523. The prepared native target fixture likewise checks damage 10, protection
consumption and no EMP mask. The 0 protection at tick 519 is expected: the
shim inserted it immediately before the tick-520 step. This observation does
not establish sound/visual behavior or other damage and shield combinations.
The wrapper returned 1 after the scripted isolated shutdown; post-run executable
and DAT hashes matched canonical repository and read-only media.

### Projectile impact impulse before EMP selection

For the canonical SHA-256 above, `FUN_00412650` (RVA `0x12650`) reads weapon
row float `+0x34` and, when nonzero, calls `FUN_0040d1f0` (RVA `0xd1f0`)
before the ID-specific EMP branch. The captured ID-6 row contains 0.5 there;
IDs 2 and 3 contain 0.3 and 0.5 respectively, while IDs 0, 4 and 8 contain 0.
At `0x40d215..0x40d22a`, the x86 stores float displacements from the vehicle
position to projectile position. At `0x40d22f..0x40d26c` it computes and stores
the float length, replacing zero by one. At `0x40d27c..0x40d294` it subtracts
the normalized displacement times the supplied magnitude from double velocity
and clears the grip byte. The native shared impact path now performs this
before EMP selection; it is called only after accepted projectile damage.

For prepared self-hit run `20261205T014719Z-3789477`, the tick-519 shot Y was
`-2.1222217082977295`, and preparation placed vehicle Y at that value plus
0.06. Tick-520 shot XYZ was `(5.482646465301514, -2.1020827293395996,
0.029999999329447746)`. The matching 512-byte telemetry record (game tick 520)
reports vehicle XYZ `(5.482646465301514, -2.0622217082977294, 0.0)`, health 90,
planar velocity `(0.0, 0.39949778725014623)` and vertical velocity
`-0.30066842847343783`. These channels map to vehicle fields `+0x738`, `+0x740`
and `+0x748`; `vel_x`/`vel_y` in the same telemetry record are seed/auxiliary
values, not planar motion. At tick 521, the sampled vertical velocity is zero
and Z remains zero. With the recorded vehicle position and magnitude 0.5, the
native impulse fixture now checks all three velocity components within `1e-5`,
grip clearing and EMP slot-1 selection. This is one bounded, prepared self-hit
comparison; exact x87 rounding, pose at the call, other weapons, moving hits and
natural opponent encounters remain unverified.

The paired ignored `qa-io/telemetry.bin` is 1,400 version-2 records of 512 bytes
each, SHA-256 `6f9d5e084bb4948bbe1a9d80422d0d7ff224421c8bfc32f873bf026f28212330`.
Its tick-520 and tick-521 records provide the post-step vehicle samples above;
the telemetry field mapping is defined in `analysis/qa_harness/shim/qa_telemetry.h`.

## Standard rear mine: prepared placement and bounded portable model

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040aef0` (RVA `0xaef0`, instructions `0x40b162..0x40b1e5`)
checks the sampled rear-action edge, grounded state and remaining charges,
emits an action record and decrements the charge. The coordinator dispatches
that record at `0x420452..0x42046e` to `FUN_0040f630` (RVA `0xf630`).
The type-0 object row initialized by `FUN_0040f060` (RVA `0xf060`) has
contact radius `0.01f` and creation sound 408. The constructor initializes
lifetime to `0x40000000`; the object's update decrements it on creation.
REA pseudocode was consulted as a hypothesis; these claims use the pinned x86
instructions. The ignored REA dossier is `analysis/raw/rea/mcr12-rear-actions-40aef0.json`.

In isolated original run `20261206T073234Z-1217302`, research instrumentation
set rear ID 0 and two charges at tick 499, then supplied held rear-key intervals
500–509 and 520–529. The original game created objects on ticks 504 and 522,
with remaining charges 1 and 0; the first object's lifetime was 1073741823
on tick 504 and 1073741805 on tick 522, when the second object's lifetime was
1073741823. Both were placed at float XYZ `(5.482646465301514,
-2.439213514328003, 0)`; sound request 408 was recorded at each activation.
The held key did not cause another activation between those edges. The compact
capture is `analysis/raw/qa-harness/mcr12-rear-mine-retry/qa-io/`;
`fun_rear_objects.bin` SHA-256 is
`2f1c7f3f9f5b70c4a8966e7fe0c7ba7168e550701203115b7a549bec8f747ddd`.
Its configuration is `analysis/raw/qa-harness/mcr12-rear-mine-retry/config.txt`;
see `docs/QA-HARNESS.md` for the trace row format and setup. The run used
headless isolation and a synthetic profile; the profile and read-only media
hash checks were restored/verified after exit.

`FunRearMineWorld` implements an isolated portable placement, age and owner
contact model, with native tests for the two captured samples. The supplied
input is already an action edge. It is wired into the native Fun drive loop. The x86
owner-contact path at `FUN_0040f900` (RVA `0xf900`) records a state after an
owner no-contact result and ignores initial owner contact; a later prepared original return is compared with the native test below. Contact dispatch at `FUN_0040fcd0` (RVA `0xfcd0`) applies the bounded
owner damage and vertical impulse described below; other participants, pool
allocation, contact side effects, presentation and the remaining rear items are open. An attempted original return after moving two units went outside
the track and destroyed the vehicle before return; two later attempts ended
before the race. None verifies mine damage or owner return.

### Prepared original owner return and standard mine capacity

In headless run `20261206T080103Z-1258959`, the isolation smoke passed. The
shim prepared ID 0 and two charges at tick 499, moved the owner 0.20 units
from the newly placed object at tick 525, and returned it to the object's
float XYZ at tick 540. This is a prepared contact, not a natural driving run.
Object slot 19 had owner-immunity byte `+0x16 = 0` at tick 524, `1` at
525 and 539, and was inactive at 540. Health was 60 through tick 539 and 30
at tick 540; sound request 409 was logged at tick 540. At tick 541 the sampled
Z was 0.004375 after the impact. The original action and health path were not
replaced by the instrumentation. The wrapper exited 0 and restored the saved
profile. `fun_rear_objects.bin`, `telemetry.bin` and `audio_events.txt` in
`analysis/raw/qa-harness/mcr12-rear-contact-driven/qa-io/` have SHA-256
`7f2546e3181c2250cfeeaa6f35ce54479ec2bcbaed4cf2c77250403b9c07361b`,
`7e2fa7ceb659bd45c979acb68157a795ef6c3a6d5ca33d2a201fadaa001246cd` and
`6771eaf63b8458a75ba193f59a121f447a92275013b467823ae66434d17928c3`.

For the pinned binary, `0x40fcff..0x40fd55` calls damage 30, then on
acceptance calls `FUN_0040d190` (RVA `0xd190`) with `0.55f`; if health is
nonnegative, `0x40fe84..0x40fe94` calls the radial impulse helper with `1.0f`.
A blocked hit branches directly to object removal at `0x40fee1`. The portable
owner-contact model now applies these branches; its regression matches the
prepared health and removal samples. Vertical velocity `0.55f` and blocked
contact behavior are statically supported and native-tested but were not
directly recorded in this original run. The drive loop forwards accepted self hits to its existing attribution path and requests sounds 408/409; collision side effects and explosion presentation remain open.

The Fun initializer at `0x422c39..0x422c57` selects the definition's `+8`
field and passes the selected ID, saved level and field to `FUN_0040cf30`
(RVA `0xcf30`), which stores the level and multiplier at car `+0x95c/+0x960`.
Type-0 initialization at `0x40f093` sets definition `+8` to 1. The native
loadout mapping now initializes the standard mine's ammunition to its level
and the existing refill helper restores that count. This capacity mapping is
static-derived and native-tested; the prepared capture injected two charges
and does not verify garage-to-race initialization. No values are inferred for
other rear items.

### Native standard-mine integration

The native frontend now forwards the selected pilot's rear-weapon SDL binding
and the installed standard-mine ID to the Fun drive loop. One charge per level
is initialized from the garage and restored by Ammo Up. The loop consumes the
input edge, updates the mine model, forwards accepted self-hits to the existing
Fun attribution logic, and requests positional sound resources 408 and 409.
A temporary red 3-by-3 projected marker represents each mine; it is not the
original model. Reset clears the model and input latch.

The native, synthetic-profile frontend smoke buys a standard mine on model 2,
holds the scripted rear input from ticks 400–409; the six-tick sampler creates the edge at tick 402. It then prepares a 0.20-unit owner
separation and return at ticks 425 and 440. It observes charge 1 to 0, one
placed mine, 80 to 50 health on return, removal, and sound requests 408 and
409. The preparation is intentionally artificial. Run with canonical local
assets and an isolated X server:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --mine-fixture
```

The original capture above used a prepared slot and a different vehicle; the
native smoke validates the integrated path, not an identical input/pose replay.
Exact physical input timing, natural driving and contact, opponent hits,
shared pool saturation/eviction, empty-ammo sound 414, effect and original-model
presentation remain unverified. Oil and glue integration is recorded below;
other rear items remain unimplemented. The native QA
script mask `0x200` denotes rear input; the original shim's separate `0x80`
mask has a different namespace.

### Rear input sampling

The original prepared rear capture `20261206T073234Z-1217302` records raw
input mask `0x80` from ticks 500–509 and 520–529. Its vehicle driver-button
bit `0x10` remains clear through tick 503, is set at 504, clears at 510,
remains clear at 520–521 and is set again at 522; it remains set at 530–531
even though the raw mask has cleared. Objects appear at 504 and 522. The
input polling grid is six ticks in this bounded run, consistent with the
existing `FUN_00447f50` control trace. At `FUN_0040aef0` RVA `0xaef0`,
`0x40af0e..0x40af24` computes current `+0x89c` AND NOT previous `+0x8a0`;
`0x40b163` tests bit `0x10`, and `0x40b43f..0x40b446` copies the current
buttons into the previous field. All addresses refer to the canonical
SHA-256 stated above.

The native rear input now samples the held state on the six-tick grid and
creates an action only on a sampled rising edge. A regression using the
recorded masks produces events at 504 and 522; a native-only test verifies
that a press and release entirely between polls is not sampled. The integrated
scripted smoke holds rear during 400–409 and sees the drop at 402. A separate
native smoke buys the mine and holds the configured left-Alt key for 300 ms
on a private Xvfb display; it observes a drop and sound 408. It does not
compare exact input timing with the original. Reproduce it with:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --mine-physical
```

The full original-vs-native vehicle trajectory, physical-event timing and exact phase
across session transitions remain unverified. An attempted REA/Ghidra query
failed because its temporary workspace exceeded quota; no REA result is claimed
for this query, and the x86 instructions and retained runtime trace are the
evidence used.

### Rear oil placement and prepared owner contact

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040f060` (RVA `0xf060`) initializes definition 1 with interaction kind
10, zero contact radius, one charge per level and sounds 410/411. The kind-10
branch in `FUN_0040fcd0` (RVA `0xfcd0`, `0x40fd60..0x40fd9c`) assigns
`3 * tick_rate / 2` to vehicle `+0x878`, checks previous recovery `+0x87c`,
and requests the contact sound only when that previous value is zero; it does
not consume the object. `0x409548..0x409562` publishes the prior value before
the object pass.

In isolated original run `20261206T083600Z-1306852`, the shim prepared rear ID
1 and two charges at tick 499. One scripted press placed slot 19 at tick 504,
reduced charges to one and requested sound 410. The shim moved the owner 0.20
units away at tick 525 and returned it at 540. The object's owner separation
byte changed 0 to 1 at 525. At 540 health stayed 60, recovery changed 0 to 180,
and sound 411 was requested; the object persisted, lifetime 1073741787.
Recovery stayed 180 through sampled tick 550 while contact continued, with no
additional 411 request. This is prepared, not natural driving. The isolated
runner exited 0, and the profile was restored. Compact captures under
`analysis/raw/qa-harness/mcr12-rear-oil-driven/qa-io/` have SHA-256:
`fun_rear_objects.bin` `e452879b791502487e2035d8d261fb9045afcdabb0d194b1af6711945ef122cd`,
`telemetry.bin` `cc45dd317e310c026410769bec614124d8729b5c2c584bec1478f1edade22078`,
and `audio_events.txt` `dca1a3603decf437025669bd1fcf1722cca03645a067a492849fe9f9a8d81477`.

The native rear-object world and loadout now support ID 1: oil consumes a
charge, survives contact, refreshes recovery to 180 and requests 411 on first
contact, while 410 is requested on placement. An isolated native fixture buys
oil, prepares an owner return, and checks persistent object, recovery, health
and the sound requests. Unit tests also cover two simultaneous oil contacts
using the same previous-recovery snapshot. Reproduce the frontend fixture with
canonical local assets:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --oil-fixture
```

Natural contact, other participants, full skid/control trajectories, shared
allocation and interactions with environmental hazards remain unverified. The
viewer uses a temporary gray marker, not the original oil sprite. Only the cluster mine remains unimplemented.

### Rear glue placement and prepared owner contact

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040f060` (RVA `0xf060`, `0x40f105..0x40f13e`) initializes definition
2 with interaction kind 11, one charge per level, zero contact radius and
sounds 412/413. `FUN_0040fcd0` (RVA `0xfcd0`, `0x40fda1..0x40fdd0`)
sets vehicle byte `+0x7a6` and requests sound only if previous byte `+0x7a7`
is clear; it retains the object. At `0x409542..0x40955a`, the vehicle step
publishes the previous glue byte. Existing vehicle dynamics use the glue flag
in the instruction-derived grip path.

In isolated original run `20261206T085226Z-1329163`, the shim prepared rear
ID 2 and two charges at tick 499. One scripted press created object slot 26
at tick 504, reduced charges to one and requested sound 412. The shim moved
the owner 0.20 units away at tick 525 and returned it at 540. The object
owner-separation byte changed 0 to 1 at 525. At tick 540 the glue bytes were
current=1, previous=0, health remained 60, object lifetime was 1073741787 and
sound 413 was requested. At 541–550 both glue bytes remained 1, health stayed
60 and the object remained; no second 413 request was logged. This is prepared
contact, not natural driving. The runner exited 0 and restored the profile.
The ignored compact captures under `analysis/raw/qa-harness/mcr12-rear-glue-driven2/qa-io/`
have SHA-256: `fun_rear_objects.bin`
`95b6ccd45ceee15792084917f67be9418287d8ac7313df423d8c6cbd5afb51d8`,
`fun_rear_contact.bin` `da068bb5fbbc537f8eaa8f55909a80d7439a562eb0ffb47c6bf62dea5a57b360`,
`telemetry.bin` `774c4d13363993b69b1773f7e48d4200ba7b779182e2cbf56c829e6e19dcd963`,
and `audio_events.txt` `f230090a096e21d82dea765f81c5ba6527ab987bb42cee13df727a050f432a3a`.
A prior attempt terminated before race entry; its saved profile was restored
and checked before the successful run.

The native rear-object world and loadout now support definition 2. A portable
fixture matches placement, lifetime, first and continuing contact state and
health; a separate synthetic-profile frontend fixture buys glue, prepares an
owner return, and checks flag, persistent object and sounds 412/413. The native
fixture uses a different vehicle and is not a trajectory replay. Run with
canonical assets and a private display:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --glue-fixture
```

Natural/opponent contact, moving grip trajectories, simultaneous environmental
hazards, shared object-pool behavior and original appearance remain open. A
temporary green projected marker is used; The cluster mine is not implemented.

### Rear EMP mine placement and prepared owner contact

On the canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040f060` (RVA `0xf060`) initializes rear definition 3 with kind 1,
one charge per level, radius `0.01f`, placement sound 408 and impact sound
ID -1. The kind-1 branch in `FUN_0040fcd0` (RVA `0xfcd0`,
`0x40fef2..0x40ffcb`) applies 10 damage, invokes `FUN_0040e5a0` for the
electronics effect and removes the object. `FUN_0040e5a0` checks protection
at `0x40e612..0x40e663`. `FUN_0040aef0` returns without producing actions
while electronics mask `+0xa1c` is nonzero (`0x40af28..0x40af40`).

In isolated original run `20261206T133326Z-1559580`, the shim prepared rear ID
3 and two charges at tick 499. A scripted press created slot 19 at tick 504,
reduced charges to one and requested sound 408. The shim moved the owner 0.20
units away at 525 and returned it at 540. At 540 the object was inactive,
health changed 60 to 50, source changed -1 to 0, electronics mask changed
0 to 1 and slot-0 counter became 360; it was 359 at 541. The original passed
sound ID -1 on impact. This was a prepared owner contact, not natural driving.
The isolated runner exited 0 and restored the profile. Ignored captures under
`analysis/raw/qa-harness/mcr12-rear-emp-driven/qa-io/` have SHA-256:
`fun_rear_objects.bin` `76df41bc4a0f61412da8456f3d30f925a4b739a41741d8f1af4b1681aae6c7f6`,
`fun_emp.bin` `d45695e7dbb4dc22a81a5e98470e8ac99c61b9348a4579c2a16b6b3e905b1618`,
`audio_events.txt` `0d0087c9a65211afce350d27bdfbd89a8cabed7d8c33d9c9c40af6b3814cc6aa`,
and `telemetry.bin` `94f9b284106e1b2318f0d70edc592ea2561eab3db5e8497b0d3e3e93d14978d0`.

The native rear world and loadout now support ID 3. Its prepared owner test
matches damage, removal, mask and counter, and native-only tests cover the
protection branch and suppression of front and rear actions during EMP. The
frontend fixture buys the EMP mine and prepares owner separation and return;
its vehicle/setup differs from the original and it is not a trajectory replay.
Run with canonical local assets and a private display:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --emp-mine-fixture
```

Natural/opponent contact, the protected original EMP-mine hit, action-edge
state across electronics expiry, exact effect presentation and shared-pool
behavior remain unverified. Native rendering uses a temporary magenta marker;
the no-sound `-1` original request is not forwarded as an audio event. The
cluster mine remains unimplemented.

### Rear cluster mine: prepared contact and timed split

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040f060` (RVA `0xf060`) defines rear ID 4 as interaction kind 2,
lifetime input `0.9f`, one charge per level, radius zero and sounds 408/409.
`FUN_0040f630` at `0x40f7b6..0x40f7ea` converts its lifetime to 108 updates.
The kind-2 branch of `FUN_0040fcd0` (`0x40fe2c..0x40fedc`) applies 40
damage and marks the object inactive. `FUN_0040f900` (`0x40fa62..0x40fa75`)
decrements lifetime and calls `FUN_004101c0` (RVA `0x101c0`) on expiration.
The latter (`0x4101cb..0x410269`) requires lifetime exactly -1, requests sound
409 and calls `FUN_00411390` eight times with projectile ID 9 and directions
`cos(i*a), sin(i*a)` for `i=0..7`, where the PE float at `0x45c5c0` is
`0x1.921fb4p-1f`. The projectile pass precedes the object pass at
`0x4204e1..0x4204ec`.

In isolated run `20261206T134842Z-1577076`, the shim prepared rear ID 4 and
two charges, then moved the owner away at tick 525 and back at 540. The
original created slot 19 at tick 504 with lifetime 107, Z 0.01 while car Z was 0, and one remaining
charge. The constructor applies its descriptor Z offset at `0x40f889..0x40f89f`. On the prepared return, health fell 60 to 20, source changed -1 to 0,
the slot became inactive with lifetime -2, sound 409 was requested, and no
split occurred. This is a prepared contact, not natural driving. Ignored
`fun_rear_objects.bin`, `fun_emp.bin` and `audio_events.txt` hashes are
`5fd9aab294ba894621bc3c77b89d56136b10c83e1d0d2fe9959246d408d822e6`,
`b01cff19ceae1da475ae0deda074428bff019aace25fee518310238f951c881b` and
`6771eaf63b8458a75ba193f59a121f447a92275013b467823ae66434d17928c3`.

In isolated run `20261206T135237Z-1582052`, the same prepared rear input
was used without moving the owner. Slot 19 reached lifetime 0 at tick 611
and -1 at 612; sound 409 and eight ID-9 shots appeared at 612. They had
speed 0.2 and lifetime 360; at 613 they had advanced one step and lifetime
was 359. The 56-byte ID-9 definition records damage 20, speed 0.2, reflection,
vehicle-hit removal and 3-second lifetime. Both runs passed private display
isolation, exited 0, restored the profile and retained canonical EXE/DAT hashes.
Ignored capture hashes: `fun_rear_objects.bin`
`9c725b2e05ea9b3516ebbb5733bee34e3e1e393b5167e19016050ca0eff5cddb`;
`fun_projectile_612.bin`
`02577b8ad44a31900a518c5cc3e143f053803309bd737c9b1e722760b07cb24a`;
`fun_projectile_613.bin`
`810f455571c5adccc0b2c138b454bd6dc8d3fd4d194524b9c7d947166cb698b3`;
`fun_weapon_defs.bin`
`14f177b10b5399e95c3d1c903e087712533db6723db1e0573b176e68d3bc163c`.
Reproduce with `analysis/raw/qa-harness/mcr12-rear-cluster-driven/probe.py`
and `analysis/raw/qa-harness/mcr12-rear-cluster-expiry/probe.py`, using the
local canonical media and the isolated runner; these scripts and traces are
ignored local artifacts.

The native model supports prepared placement, owner contact and timed eight-shot
spawn after the current projectile pass. Portable tests check the contact,
expiry tick, all eight initial directions and speeds, and their next-step XY and lifetimes. This is a
bounded comparison, not proof of full trajectories or natural gameplay.
The synthetic-profile native garage/race fixture buys the cluster mine on a
compatible model and checks the timed split and sounds 408/409:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --cluster-fixture
```

Opponent contact, fragment hit and bounce outcomes, shared pool exhaustion,
x87 edge cases and original models/effects remain unverified.

### Cluster fragment trajectory and prepared owner impact

The original expiry run `20261206T135237Z-1582052` also recorded the first
two ID-9 slots through tick 649. A native replay using canonical world 41
matches their sampled XYZ, lifetime and owner-immunity counter at ticks 613,
620, 630, 640 and 649 within `1e-5` for XY and `1e-6` for Z. At tick 649,
the original counters are 5 and 6 respectively; both were 6 at tick 640.
This does not verify the other six slots after tick 613, edge impacts or other
courses. The ignored compact trace SHA-256 is
`f3d6aa76978f75e82702589715b4b6d8247ec0b281ce9a4dbb7a192fc2434073`.

In isolated run `20261206T140855Z-1604647`, the shim prepared the same rear
loadout and input. At tick 660, after the first fragment's owner-immunity
counter reached zero, `FUN_PREPARE_CLUSTER_HIT=1` moved the owner 0.06 units
ahead of it without changing the fragment. At tick 661, health fell 60 to 40,
source changed -1 to 0, projectile count fell from eight to seven, and
`FUN_00412650` requested sound 409 at `(5.564307213, -2.439213514)`. The
canonical x86 `FUN_004117c0` (RVA `0x117c0`, `0x4118f8..0x4119d2`)
checks contact and owner immunity, applies the ID row's damage, sets the hit
mask and expires the shot if row byte `+7` is set. The native world-41 replay
matches health, attribution, count and hit XY for this prepared case. The
native frontend now requests sound 409 for accepted ID-9 vehicle hits; it
uses a separate QA-only synthetic owner relocation to exercise the menu,
loadout, split, impact and audio plumbing.

The original runner passed display isolation, exited 0, restored its profile
and verified canonical EXE/DAT hashes. Ignored local traces have SHA-256:
`fun_projectile_trace.bin`
`5f68cb9d5413fa0102a5d621a7822e5dc3a3c8c91d3440fea9ab258d66db5203`,
`fun_emp.bin`
`600b3d1c3b49930044552130d0c5b182f99b2e0b08b6046994ad9de1a89b14c0`, and
`audio_events.txt`
`6214b829bf2cdd28ebde5eeffd55471d0191b21cf96f6b5c20520d4af95c867f`.
`FUN_004125c0` (RVA `0x125c0`, `0x4125dd..0x412647`) decrements lifetimes
and fills each expired slot from the last active record before examining the
same slot again. At tick 661, the last fragment occupies slot 0 with lifetime
311 and position `(5.540404797, -2.496960163)`; the native cleanup now uses
the same swap-and-recheck order, and the world-41 replay matches that sample.
Simultaneous removals and later collision order remain unverified in the original.
Protected impact, natural or opponent hits, bounce, audible mixing and original
visual effects remain open.

Reproduce the synthetic native integration check with canonical local assets:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --cluster-hit-fixture
```

### Cluster fragment reflection at three prepared world-41 contacts

On the canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
REA's retained Ghidra 12.2 dossier for `FUN_00412ad0` (RVA `0x12ad0`,
Evidence `ev_9432b759fab51df6a5073df5a6b35919ba37048a542fe7f1eea1612a0faca91b`)
suggests the reflecting path rewinds XY, reflects across the selected edge
and advances one full step. This interpretation was checked against the pinned
x86 and the earlier Plasma evidence in [FUN-PLASMA-EDGE](FUN-PLASMA-EDGE.md).
The runtime probe below observes the direction changes inside that routine; it
does not identify which original face or edge was selected.

In isolated run `20261206T141950Z-1619237`, the shim prepared rear ID 4 and,
at tick 505, moved the already-created mine's Y to `-0.34f` near a world-41
boundary. X and lifetime remained unchanged; this is an injected mine position,
not natural driving. The original expired the mine at tick 612 and spawned
eight ID-9 projectiles. A pre/post hook on `FUN_00412ad0` records three changes:

| Tick | Slot | Direction before | Direction after |
| ---: | ---: | --- | --- |
| 649 | 1 | `(0.707106829, 0.707106769)` | `(-0.956440926, -0.291925997)` |
| 654 | 0 | `(1, 0)` | `(-0.469883025, -0.882728636)` |
| 681 | 2 | `(0.0000000755, 1)` | `(-0.882728696, 0.469882965)` |

The native canonical-world replay matches XYZ, XY direction and lifetime for
those three slots at the tick before, at and after each change, and again at
ticks 700 and 719 (15 slot/tick samples; XY and direction tolerance `1e-5`, Z
`1e-6`). All eight shots remained active through the sampled interval. No
original sound request was logged on the three reflection ticks. The private
Xvfb isolation smoke passed; an initial scripted route stopped at car selection,
and a later private-display click sequence entered the race. The runner exited
0, restored the profile and verified canonical EXE/DAT hashes. The shim hash was
`7d54b64b72f9fd3b4f16d098654e14d5d97f5dc4baacf634c1aa4afe118fcc39`.
Ignored capture SHA-256 values: `fun_cluster_trace.bin`
`8b2713ce337d0f07bff1831286bea83ccc70d74037b9f7a551f41d0756a6581c`,
`fun_cluster_edges.bin`
`65d29c4d77aaab6365400bd452dfd499e9994fc35db0988aa1ec7c3584f44394`, and
`fun_rear_objects.bin`
`59f5bbd4b068b6d9dc0af89f085f00b37ecc1135004580ab523e659e6a444f03`.

The local ignored runner is `analysis/raw/qa-harness/mcr12-cluster-edge/probe.py`;
it uses `FUN_PREPARE_CLUSTER_EDGE=1` and the isolated original runner. The
portable asset regression is `fun-objective-candidates-local-asset`, which
skips clearly when the canonical DAT is absent. The original edge identity,
other fragment trajectories, repeated reflections, simultaneous impact,
other worlds, natural placement and full 3D collision behavior remain open.

## Rear-weapon status strip

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0043dc50` (RVA `0x3dc50`) reads rear ID `+0x958` and remaining charges
`+0x964` at `0x43dddc..0x43de10`; ID -1 suppresses the slot. At
`0x43dff0..0x43e058` it draws the rear-ID frame from the bank at HUD `+0x2e0`
and the charge frame from `+0x2d4`. The initialization at
`0x43b2d9..0x43b33a` associates `+0x2e0` with DAT 231, while `+0x2d4` is
DAT 229. The drawing offsets and 640-pixel pitch place their origins at
`(90,462)` and `(106,462)` for the one-player 640x480 strip. DAT 231 has five
16x16 RGB565 frames and DAT 229 has six 8x16 count frames. The frame selector
`FUN_0043fda0` (RVA `0x3fda0`) clamps negative indices and wraps by frame
count. REA/Ghidra 12.2 dossier
`ev_00670d75dcab48bc0fb0b5e7f72a3d3d378be433e043e25a3f62c019de8bdaa0`
was treated as a hypothesis and checked against the x86 instructions.

Five isolated original runs prepared two charges of rear IDs 0–4 and fired
one. At post-HUD tick 649, their icon crops each match the corresponding DAT
231 frame in all 256 RGB565 pixels, and their count crops match DAT 229 frame
1 in all 128 pixels. The respective full-frame SHA-256 values are:

| Rear ID | Original run | Full post-HUD PPM SHA-256 |
| ---: | --- | --- |
| 0 | `20261206T080103Z-1258959` | `c3ebf97933ae4e79c26973f5eb8d9681e9177ac4d1b713beeda78c8625d35bab` |
| 1 | `20261206T083600Z-1306852` | `48bf46d4cb4ab8099a87719e0951256870ee7b7ff5ad26c6c34b94a745d99b67` |
| 2 | `20261206T085226Z-1329163` | `bc267872d957a896fb078bf69c72dfa6fdd80bcb881b3b3df5a1fd6da9cf016f` |
| 3 | `20261206T133326Z-1559580` | `45e633bdf67169f8a679c1ebb5fe4b68b2212c20ff516528e60e67f007305e01` |
| 4 | `20261206T134842Z-1577076` | `a3ded548e30ddd1a1441ebfe07c58da1032051d2fac7a27fadc46f10147eeec9` |

The native Fun renderer now draws the installed rear ID and live remaining
charges, including updates after firing and Ammo Up. A synthetic-profile
frontend fixture buys two standard-mine levels, fires one and compares its
24x16 HUD region to the first original capture: all 384 pixels match as
RGB565; the cropped byte-stream SHA-256 is
`f327186ebd7fa49283873a0c91e8a2c64c1d32b6b972dfb124c6f77bce0f5756`.
The native full PNG SHA-256 is
`7937990b87eb2f7dcd41b3a7ed1d80d668c5dec45c686a5808b6e353605bcd70`.
The original slot/charges were prepared and the two captures use different
cars and gameplay; only the indicated icon/count rectangle is compared.
The native synthetic unit tests also cover zero charges and an empty rear slot.
Reproduce the native integration check with canonical local assets:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 241 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --rear-hud-fixture
```

The original `+0x970/+0x978` extra-equipment indicator uses DAT 232 and is a
separate path; it is not the Active armor byte `+0xb8c`. The extra icon and live count now have a bounded Nitro comparison below. Original redraw timing, zero-count
rear frames, live rear Ammo Up presentation, split-screen/other resolutions,
and full-frame HUD parity remain unverified.


## Prepared Nitro activation and status strip

Canonical `AsphaltDuell.exe` SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The pinned instructions in `FUN_0040aef0` (RVA `0xaef0`, VAs
`0x40b229..0x40b3b8`) check the sampled extra-action edge, remaining
charges, extra ID 1 and a nonpositive boost timer; they consume one charge,
write float `4.0` at vehicle `+0x870` and write `(14 * 120) / 10 = 168` at
`+0x874`. The active-vehicle and nonzero-EMP guards apply. In
`FUN_00408590` (RVA `0x8590`, `0x408629..0x408688`), positive timer
updates decrement it and add `+0x870 * forward / 120` to planar velocity;
otherwise the float is cleared. `FUN_004229f0` copies the extra ID and
capacity to `+0x970/+0x974`; `FUN_0040ed20` restores `+0x978` from capacity.

**Observed, prepared:** isolated run `20261206T145849Z-1675683`, world 41,
scripted extra input and `FUN_PREPARE_EXTRA=2`, set ID 1, capacity 3 and
remaining 3 at tick 499. The original `fun_extra.bin` records 3/0
(count/timer) at 503; 2/168 at 504; 2/167 at 505; 2/150 at 522 despite
a second press; 2/0 with boost float 4 at 672; 2/0 with float 0 at 673;
and 1/168 at 702 after a third press. The shim reported a clean finish at
tick 849, the runner exited 0, and the saved profile was restored. The local
trace `analysis/raw/qa-harness/mcr12-nitro-prepared/qa-io/fun_extra.bin` has
SHA-256 `706c21cbb3dd09a106b214426f3ed9dbfa60a151e501e738a42011c47ca674f6`.
These are prepared charges, not evidence of an original garage purchase.

**Native:** the configured extra key, six-tick action sampler, remaining
charges, activation guard and velocity contribution are wired to the Fun
loop. A native regression checks the original timing samples and a synthetic
garage smoke buys two Nitro levels, activates once, then verifies the active
guard. Its count-one HUD rectangle matches the original prepared tick-849
DAT-232 icon and DAT-229 count: all 384 RGB565 pixels, SHA-256
`f06a6deae203bd7c5cb27e9c398c8794cf4e2338fa4ce5e886888d69506fdac1`.

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --nitro-fixture
```

**Limits:** original garage purchase, natural extra pickup, EMP and airborne
boundaries, other cars and tracks, moving starts, broader boost precision and normal
audible/visual effects have not been compared. Jumpjets have a separate bounded comparison below. HUD zero count, refill
redraw and other resolutions remain unverified.


## Prepared Jumpjet activation and vertical motion

The canonical executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
`FUN_0040aef0` (RVA `0xaef0`, VAs `0x40b229..0x40b2a1`) requires the
sampled extra-action edge, positive `+0x978`, extra ID 0 and nonzero ground
contact byte `+0x7a5`; it decrements the charge and calls `FUN_0040d190`
(RVA `0xd190`) with float `0.88`. That routine rounds the planar forward
dot product, sine of pitch and their product to float, adds the float
argument and stores a double at vertical velocity `+0x748`. At `0x40b2d5`
the caller requests positional sound resource 366. Two particle records are
also generated; their presentation is not reconstructed here.

**Observed:** isolated prepared run `20261206T151351Z-1696839` on world 41
set ID 0 and three charges at tick 499; scripted presses reached ticks 504,
522 and 702. At tick 504 the original consumed a charge and wrote vertical
velocity `0.8799999952316284`; contact was 2. At 505 contact became 0. The
press at 522 while airborne left two charges. At tick 702 contact was again
2, the second charge was consumed and the same velocity restored. The audio
trace recorded resource 366 at both 504 and 702. The shim completed at 849,
the isolated runner exited 0 and the profile was restored. This was a prepared
loadout, not an observed original garage purchase. The local 29-word-per-row
`analysis/raw/qa-harness/mcr12-jumpjet-prepared/qa-io/fun_extra.bin` has
SHA-256 `9c2f80c0c10c7f9abc089c9213d1a7cf2d61affdbb14b1b95626ef954b5cd3ea`.

**Native comparison:** a synthetic-profile garage run buys two Jumpjet
levels on the compatible first car, activates at native tick 402, rejects
the second press while airborne, and activates again at tick 600, matching the
original relative timing and remaining charges. The immediate vertical velocity matches
within `1e-7`. With the activation ticks aligned, original/native height and
vertical velocity match within `1e-5` at relative ticks 1, 6, 18 and 36,
covering ascent and early descent. Two requests for sound 366 are logged;
audible mixing is not compared. The native count-one HUD rectangle matches
the original tick-849 rectangle in all 384 RGB565 pixels; SHA-256
`b5a1859e37189705652d111d92e1493ed7a15b82521c8b0e4de4c39a2ef548f0`.

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --jumpjet-fixture
```

**Limits:** other purchase levels, sloped activation, other cars and tracks,
EMP boundary,
particle effects, sound mixing and full-frame presentation remain open.


## Nitro trajectory and Fun garage upgrade levels

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_0040d440` (RVA `0xd440`, `0x40d633..0x40d696`) adds 20 health
per armor level, applies engine scaling to power and acceleration, and tire
scaling to acceleration. The setup caller pushes participant descriptor values
at `0x420055..0x420065`; their relationship to the native profile/garage
levels is supported for the one-level-each original runtime observation below;
other combinations and levels remain unverified.

The prepared Nitro run `20261206T145849Z-1675683`, world 41, first car, had
original power `+0x848=5.0`, acceleration `+0x868=9.0` and maximum health
`+0x904=60` in `fun_launch_car.bin` at tick 504. A first native comparison
matched through tick 675 but diverged after the tick-676 barrier impact: at
original tick 702 the native X velocity was `-0.5418085547` versus original
`-0.5739478935`. The native setup used Time Trial defaults engine 2/tire 2
and acceleration `9.8376321793`, despite an empty Fun garage loadout. This
was an implementation error, not evidence of a different original rule.

Fun setup now uses the selected garage motor, tire and armor levels, including
when rebuilding the drive context; Time Trial keeps its own defaults. A
synthetic-profile frontend smoke buys one level of each and verifies that
the race receives motor/tire/armor 1/1/1, acceleration about 9.4095, power
about 5.85 and maximum health 80. A separate original purchased-car capture
below confirms those values for one level of each. A
separate QA-only fixture prepares Nitro ID 1 with three charges on the first
car, matching the original injected loadout. Twelve original/native XY
position and planar velocity samples, aligned with original tick = native
tick + 102, match within `1e-7` in four-dimensional distance at ticks
504, 505, 510, 516, 522, 540, 564, 600, 650, 672, 673 and 702. These
include impulse start/end, a barrier collision, and the second activation;
charge and timer samples match exactly. This is not a continuous tick-by-tick
comparison and does not prove behavior on other cars, tracks or upgrade levels.

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --nitro-motion-fixture
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --upgrade-fixture
```

Other upgrade levels and models, further upgraded-car trajectories, other
profiles, natural Nitro acquisition, audio and visual effects remain open.


## Original purchased upgrades and Jumpjet startup

Canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
In isolated original run `20261206T190810Z-1924040`, a synthetic profile
selected Keep the Flag, world 41 and the first car. After buying that car,
the garage showed 150200 credits. The original screenshots show one motor,
one tire, one armor and one Jumpjet purchase; balances fell respectively to
145200, 142700, 140700 and 139700, and the corresponding level indicators
were set. At original race tick 504, the unmodified car snapshot recorded
power `+0x848 = 5.849999785423279` (double), acceleration
`+0x868 = 9.409500122070312` (float), health/max `+0x908/+0x904 = 80`,
extra ID `+0x970 = 0`, capacity `+0x974 = 1` and remaining `+0x978 = 1`.
The local `analysis/raw/qa-harness/mcr12-upgraded-original/qa-io/fun_launch_car.bin`
SHA-256 is `4bdd153387f0eb3e893b9c708c02e1eadec97f58085218d7aa1ae8b7954faa34`.
The original was not patched to set these fields. The shim finished at tick
509, the isolated runner exited 0, the mounted executable/DAT hashes matched
the canonical media, and the saved profile was restored.

The native `--upgrade-fixture` independently buys the same four level-one
items with a synthetic profile, then verifies the same power, acceleration,
health and extra charge in a Capture the Flag race on world 41. Its HUD
icon/count rectangle agrees with the original purchased-item frame in all
384 RGB565 pixels (SHA-256
`b5a1859e37189705652d111d92e1493ed7a15b82521c8b0e4de4c39a2ef548f0`).
The two runs use different Fun modes; this is a bounded setup and HUD
comparison, not proof of equivalent driving or effect activation. Higher
upgrade levels, other models and Nitro purchase remain unverified; a separate
purchased-Jumpjet motion run is documented below.

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 246 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --upgrade-fixture --timeout 180
```


## Purchased upgraded car and moving Jumpjet comparison

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
isolated original run `20261206T192409Z-1945049` selected Capture the Flag,
world 41 and the first car. A synthetic profile bought one motor, one tire,
one armor and one Jumpjet level through the original garage. Unlike the
prepared Jumpjet probe, `FUN_EXTRA_TRACE=1` only observes the equipment
fields and does not alter the loadout. Scripted input held Up at ticks
400–699 and pressed the purchased extra at 500–509. At tick 504 the original
consumed its only charge, set vertical velocity to `0.8799999952316284`
and requested sound 366; the trace then follows airborne motion, a barrier
contact and the eventual grounded state. The runner exited 0 and restored
the saved profile. The local
`analysis/raw/qa-harness/mcr12-upgraded-moving/qa-io/fun_extra.bin` SHA-256
is `afd8dbcf411654cd00fe01f9e70509950f27bbc5afcb9a3d8782e9a5761ec7f1`.

A native synthetic-profile fixture buys the same items on the same car and
track, and supplies the same tick-indexed Up and extra inputs. Its Capture
the Flag session uses a score limit; the original used a one-minute limit,
which did not expire during this sample. At ticks 498, 500, 503, 504, 505,
510, 516, 522, 540, 560, 580, 600, 650 and 680, XYZ position, XYZ velocity
and pitch differ by less than `1.5e-6` per component in this run; sampled
airborne state and remaining charge agree exactly. The native fixture checks
those components with `3e-6` tolerance, checks the tick-504 consumption and
one sound-366 request, and compares the pre-activation count-one HUD region.
This covers selected samples of acceleration, takeoff, early and late descent,
contact and post-landing movement; it is not a continuous trace comparison.

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 247 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --upgraded-motion-fixture --timeout 180
```

Other upgrade combinations, cars, tracks, steering, sloped activation,
simultaneous pickups and the original particle/audio presentation remain
unverified. The exact barrier identity and all intervening frames were not
compared.


## Purchased Jumpjet Ammo Up restoration

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
isolated Capture world-41 run `20261206T195602Z-1983091` bought level-one
motor, tires, armor and Jumpjet in the original garage. Scripted Up at ticks
400–699 and extra input at 500–509 consumed the actual purchased charge at
tick 504. The read-only `FUN_EXTRA_TRACE` records extra ID/capacity/remaining
`0/1/1` at 503, `0/1/0` at 504 and 649, and `0/1/1` at 650–652.
`FUN_PREPARE_REFILL=3` moved only the car XYZ to a live definition-10 object
before the tick-650 update; the original contact and reload path supplied the
change. Sound requests 366, 419 and 423 were recorded at ticks 504, 650 and
650 respectively. The source was the pinned reload path `FUN_0040ed20`
(RVA `0xed20`, capacity load/store at `0x40ed41` and `0x40ed5a`); contact dispatch is
`FUN_0040fcd0` (RVA `0xfcd0`).

The local `qa-io/fun_extra.bin` SHA-256 is
`c148ace34600d1b68f270eafb450e396295802e9e56d2af95a63de24cda9cb06`;
`qa-io/audio_events.txt` SHA-256 is
`a5879dbade8dad21b7078cd03cde7f351d36af1de96d5038b84e413099f25ef7`
under `analysis/raw/qa-harness/mcr12-purchased-jumpjet-refill/`. The menu
automation was recovered on the isolated display after an initial timing
delay. After the relevant samples were captured, a deliberate isolated Wine
shutdown returned runner status 1; the profile was restored with SHA-256
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
The nonzero runner status limits the run; the trace is not evidence of a
normal finish or unattended successful automation.

The native synthetic-profile frontend buys the same upgrades, applies the
same inputs and prepares only car XYZ at a live Ammo Up on update 650. It
checks the purchased extra capacity, charge `1 -> 0 -> 1`, and sound requests
366, 419 and 423; it also compares thirteen prior motion samples to the
previous original run within `3e-6`. The original and native use different
limit settings that do not expire during this interval. The original contact
was prepared, so natural traversal, other extras, simultaneous pickups and
audio mixing remain open. Reproduce the native fixture with canonical assets:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -n 248 env TMPDIR=/var/tmp python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --extra-ammo-fixture --timeout 180
```


## Natural two-participant Deathmatch Missile kill and respawn

On canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`, isolated
interactive run `20261206T204933Z-2050161` launched two local synthetic
profiles (`Alpha`, driver slot 0, and a stationary second participant) in
Deathmatch on world 41 with zero state injection (`FUN_DUEL_POSE_TRACE=1`,
read-only). Player 0 legitimately purchased three ID-3 Missile rounds in the
original garage and steered via keyboard inputs (`up/down/left/right/front1`)
after countdown:

- Tick 558: Missile #1 launched from `(5.277207, -2.642269)` with speed
  `2.86735` and direction `(-0.94005, 0.34104, 0)`.
- Tick 569: Missile #1 struck stationary Player 1 at `(4.852646, -2.439214)`,
  reducing health `60 -> 20` and setting damage attribution `source = 0`
  (`score[0] = 0`, `active = 1`).
- Tick 576: Missile #2 launched from `(5.056843, -2.563407)` with speed
  `2.48499` and direction `(-0.92388, 0.38268, 0)`.
- Tick 581: Missile #2 struck Player 1, reducing health `20 -> -20`, clearing
  `active` to `0`, preserving `source = 0`, and incrementing attacker `score[0]`
  from `0` to `1`.
- Tick 701 (`581 + 120`): Player 1 respawned with `active = 1`, `health = 60`,
  `source = -1`, and `z = 0.199792`.

The runner exited cleanly with status 0 and restored `AsphaltDuell.ini` to
SHA-256 `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
Trace SHA-256s under `analysis/raw/qa-harness/mcr12-natural-duel-interactive/qa-io/`:
`fun_duel_pose.bin` `1825033f2768beca36042bc391ab1d616049465386f5d318909663c892b95191`,
`fun_projectile_trace.bin` `cb439ecca8d7cef037223df4c316b7f8b22ea30fc6cea2beec078daaaf8d11e9`,
`fun_state.bin` `1356b565827b3c8a382aa3402ab8471b0e5f51853fb43e12c8af024ed3411b7d`.

A deterministic native regression in `tests/fun/fun_mode_session_test.cpp`
(`fun-mode-session`) replays both captured launch poses/velocities and target
poses on flat geometry with `FunFrontProjectileWorld`, `FunCombatAttribution`,
`FunModeSession`, and `FunVehicleLifecycle`, verifying Missile #1 launch speed,
`60 -> 20` health with `source = 0`, Missile #2 lethal hit (`20 -> -20`),
`score[0] = 1`, `combat_result(0, 1) = 1`, and the 120-update respawn (`health = 60`,
`pos_z = 0.2F`). Other weapons, moving targets, natural multi-player results,
and non-flat terrain remain open.


## Fun Mode HUD layout, Keep decimal score, and minimap flag marker

Static disassembly of `FUN_0043c390` (`0x43c390..0x43d45e`), `FUN_0043be10`
(`0x43be10..0x43c279`), `FUN_0043af80` (`0x43af80..0x43b060`), and `FUN_0043e4c0`
(`0x43e4c0..0x43e6ab`) on canonical `AsphaltDuell.exe` (`75df2508...`) plus
captured post-HUD original frames (`fun-candidate-world41/qa-io/frames_full/frame_full_000000.ppm`
and `fun-keep-carrier-loss-probe-20261204/qa-io/frames_full/frame_full_000800.ppm`,
with `hud_dump.txt`) establish three Fun HUD behaviors:

1. **Keep the Flag `PTS: X.Y` decimal score (`0x43e4c0..0x43e6ab`):** for
   selector `9` (`Keep the Flag`, `0x43e56b -> 0x43e5e3`), `PTS:` (DAT `241`)
   is followed by optional hundreds, the tens digit `((score % 100) / 10)`,
   the `8x8` decimal dot sprite (`DAT 225` / `0x43affc` / `hud+0x2a4` at `+14y` from `0x43e641..0x43e656`,
   after `edi += digit_width - 6`), and the ones digit `(score % 10)` at
   `edi + 7`. Original Keep frame `frame_full_000800.ppm` displays `PTS: 0.2`.
   Deathmatch and Capture the Flag render integer `PTS: N`.
2. **Minimap 5x5 blue `x` flag marker (`0x43d340..0x43d447`):** when `hud+0x54`
   is set (`0x43c244..0x43c26d` for modes `8` and `9`), `FUN_0043c390` draws
   the 9-pixel 5x5 blue `x` (`0x001b`/`0x001f` from `hud+0x1e8..0x218`) around
   the projected objective coordinate (`(-2,-2),(+2,-2),(-1,-1),(+1,-1),(0,0),(-1,+1),(+1,+1),(-2,+2),(+2,+2)`).
   Original CTF tick-0 and Keep tick-800 frames both show this 9-pixel marker.
3. **1-player minutes-limit timer (`0x43c0d8..0x43c0df`):** `FUN_0043be10` sets
   `hud+0x4c = 500` (`0x1f4`) and `hud+0x50 = 44` (`0x2c`), matching `hud_dump.txt`
   and `frame_full_000800.ppm` (`00:56:31` at `y=44..61`). Original tick-0 CTF
   `frame_full_000000.ppm` also shows no Time Trial countdown lamps.

Native `hud_draw_fun_score` and `hud_draw_minimap_flag_marker` in
`include/mcr/render/time_trial_hud.hpp` and `src/app/native_race_viewer.cpp`
implement these rules. Headless `time-trial-hud` unit tests pass, and native
`mcr-fun-frontend-smoke.py` captures on world 41 (`capture-track-0.png`,
`keep-track-0.png`) confirm the 9-pixel blue `x` minimap marker and `PTS: 0` /
`PTS: 0.0` layout. Multiplayer rank layouts and other HUD states remain open.

## Fun HUD banner stack (`FUN_0043d5a0` / `FUN_0040eb50` / `FUN_0043fdd0`)

Static disassembly of `FUN_0043d5a0` (`0x43d5a0..0x43dc4f`), `FUN_0040eb50`
(`0x40eb50..0x40ecd4`), and `FUN_0043fdd0` (`0x43fdd0..0x43fe41`) on canonical
`AsphaltDuell.exe` (`75df2508...`) establishes the Fun event-banner stack:

1. **Color interpolation (`FUN_0043fdd0`):** each active banner's 180-tick
   (`1.5 * nominal_hz`) timer blends `0xffb000` (amber-orange) toward `0xffffff`
   (white) using `alpha = clamp((timer * 255) / 180, 0, 255)` before converting
   to RGB565 via `FUN_0043ecc0`.
2. **Vertical stacking (`0x43d5a0..0x43dc4f`):** banners draw centered
   horizontally at `x = (640 - width) / 2` starting at `y = 40`, advancing
   `y_offset` by `sprite_height + 2` after each active banner up to the `219`
   (`0xdb`) vertical cap:
   - `Attack Bonus!` (`DAT 236`, `hud+0x2c0`): when combo count `> 1`, draws
     the clamped digit `2..9` at `(320, base_y + y_offset)` and `x` (`DAT 224`,
     `hud+0x2a0`) at `(320 - x_width, base_y + y_offset + 4)`, advancing
     `y_offset` by `digit_height + 2`.
   - `Armor up!` (`DAT 239`, `hud+0x2d0`) and `Ammo up!` (`DAT 234`,
     `hud+0x2b8`) follow in fixed slot order so simultaneous pickups stack
     rather than overwrite.

Native `hud_lerp_banner_color` and `hud_draw_fun_banners` in
`include/mcr/render/time_trial_hud.hpp` (wired in `src/app/native_race_viewer.cpp`)
reconstruct this stack; `time-trial-hud` unit tests and world-41 repair/ammo
frontend smokes pass.

## Natural garage-purchased Nitro, looping Nitro/EMP audio, and empty-weapon click (`414`)

Static disassembly of `FUN_0040c160` (`0x40c160..0x40c279`), `FUN_0040c280`
(`0x40c280..0x40c41e`), and `FUN_0040b100` (`0x40b100..0x40b222`) plus isolated
zero-injection Wine Capture `20261206T223935Z-2183425` (`mcr12-natural-nitro-empty`,
Model 3 with Fun starting money, garage-purchased ID-4 Laser and Nitro, profile
restored to `f3e2723dd2...`) establish:

1. **Empty-weapon click (`DAT 414` / `0x19e`):** firing an empty slot logs
   `tick=450 call=0x0040b12e id=414 result=28` in `audio_events.txt` (SHA-256
   `9a901875ff77cd3e6583eef70717c5b512cf0d120ac5e3dfae95e164de37651a`) at the
   car's XY coordinates.
2. **Nitro (`DAT 380`) and EMP (`DAT 415`) looping voices:** `FUN_0040c160`
   allocates looping channels `+0xa78` (`380`) and `+0xa7c` (`415`);
   `FUN_0040c280` starts `380` while `car_active && booster_timer > 0` and `415`
   while `car_active && emp_jammed`. In `audio_loops.txt` (SHA-256
   `4b77111895f532b543021502ac815b3003e6663d5bd1b6ef28e343c8182f7a54`), slot 2
   (`id=380`) transitions from inactive (`flags=0x00000001`) at tick `503` to
   active (`flags=0x00000020 gain=255 pan=0 hz=22050 loop=1`) for ticks
   `504..539` after natural Nitro activation (`fun_extra.bin` SHA-256
   `2a89308c02a6ee665393e1a7011a90974129f004721197af54c8d1cd3eacc095`).

Native `SoundId::nitro_loop`/`empty_weapon`/`emp_loop` (`include/mcr/audio/sound_event.hpp`),
`RaceAudioControls::step` (`src/audio/race_audio_controls.cpp`), `on_fun_empty_weapon`
(`src/app/native_original_drive_loop.cpp`), and 4-slot `loop_slots`
(`src/app/native_race_viewer.cpp`) implement this behavior; `audio-clip` tests
pass.

## World-43 Keep the Flag and uninterrupted `>13` periodic awards

Isolated zero-injection Wine run `mcr12-keep-world43-uninterrupted` (canonical
`75df2508...`, profile restored to `f3e2723dd2...`) selected Keep the Flag on
Fun track index 2 (`course_id = 43`, 2-minute limit `time_cfg = 7200`), drove
target-guided to natural pickup at tick `547` (`carrier: -1 -> 0`,
`score: 0 -> 1`, `counter: 239`), and held the flag uninterrupted through `15`
periodic awards to `score = 16` (`PTS: 1.6` in `orig-keep-world43-pts15.png`,
SHA-256 `37bd9960e97d845143e10e2dbdb069722211b79720def273540f2460411ad9ed`) at
ticks `787, 1028, 1269, 1510, 1751, 1992, 2233, 2474, 2715, 2956, 3197, 3438, 3679, 3920, 4161`
(first interval `240` ticks after pickup, followed by fourteen exact `241`-tick
intervals). Trace SHA-256s: `fun_lifecycle.bin`
`13803d75a50467873758ee9482b294fb34076824f2865bf0ec1989cf62048901`, `fun_state.bin`
`6da2698d4df900fa9bf5eb7bc9aafd1435dd4f875d8a7c9060bf07d40d724564`.

## Rear-object `DAT 357` BM15 sprite banks (`FUN_0040f060` / `0x424cb0`)

Static disassembly of `FUN_0040f060` (`0x40f44f..0x40f496`) and the `DAT 357`
effect loader (`0x424cb0..0x424dd4`) on canonical `AsphaltDuell.exe`
(`75df2508...`) maps the five rear-equipment definitions (`0..4`) to effect IDs
`{40, 50, 51, 41, 42}` inside `DAT 357`:

- Definition `0` (Standard mine, effect `40`): offset `73313`, `10` frames,
  frame 0 `24x12` at anchor `(-11, -7)`.
- Definition `1` (Oil, effect `50`): offset `85703`, `10` frames, frame 0 `40x15`
  at anchor `(-15, -6)`.
- Definition `2` (Glue, effect `51`): offset `94356`, `10` frames, frame 0
  `40x15` at anchor `(-16, -6)`.
- Definition `3` (EMP mine, effect `41`): offset `79005`, `10` frames, frame 0
  `24x12` at anchor `(-11, -7)`.
- Definition `4` (Cluster mine, effect `42`): offset `84697`, `1` frame, `22x14`
  at anchor `(-11, -2)`.

`src/app/native_race_viewer.cpp` now loads and alpha-composites these five
`BM15` banks via `composite_bm15_sprite` (keeping the 3x3 marker only as a
fallback when `DAT 357` is absent), and `tests/formats/asphalt_duell_bm15_test.cpp`
verifies all five banks against canonical `datfile.dat`.

## Natural drive-over `Ammo Up` collection (zero state injection)

Isolated zero-injection Wine run `mcr12-natural-ammo-up` (canonical
`75df2508...`, profile restored to `f3e2723dd2...`) entered world-41 CTF
(`course_id = 41`, Model 0 Micro) with naturally equipped front slot 0
(`weapon0_id = 1`, `weapon0_level = 1`, `weapon0_ammo = 1` at tick `360`),
fired once (`mask = 0x40`) to deplete `weapon0_ammo: 1 -> 0` by tick `372`,
and then drove target-guided over active `fun_object_pool.bin` `defn = 10`
(`Ammo Up`) slot `13` at `(4.548, -0.165, 0.010)`.

- `fun_refill.bin` (`22200461a6bf821a40d30d9ac411e515baf94bb7d0c0db42ab85f668b4ae4d23`)
  transitions `weapon0_ammo: 0 -> 1` naturally at tick `552` (no
  `FUN_PREPARE_*` injection).
- `fun_object_pool.bin` SHA-256:
  `972d799edeef49adebca4b0ad23d76f9b14f0d21a4fe11dc3367b974f30450e3`.
- `audio_events.txt` records `tick=188 call=0x004100f5 id=419` (Ammo Up pickup)
  and `tick=188 call=0x00423047 id=423` (replacement pickup spawn).
- Post-collection `frame_full_000204.ppm` (`orig-natural-ammo-up.png`, SHA-256
  `8100bc6143d3edd26cc3b196d45ac4ae7bbcb5f82590102a06a03cd070ae7778`) shows the
  orange `Ammo up!` HUD banner and the refilled bottom-left weapon icon.

## Natural two-participant Deathmatch ID-4 Laser kill and respawn

Isolated zero-injection two-participant Wine run `20261207T010353Z-2318028`
(`mcr12-natural-laser-duel/run_laser_duel.py`, canonical `75df2508...`, profile
restored to `f3e2723dd2...`) purchased Level-3 ID-4 Laser in the garage on
world-41 Deathmatch and destroyed the stationary second participant in two
keyboard-aimed trigger pulls:

- `fun_duel_pose.bin` (`0fed5eb04ec8c7458196b2c2da3bf4354bdbabb571c2b4cf6f3b5d5fd4759065`)
  records `P1_TRANSITIONS: [(0, (60, 1, -1)), (564, (20, 1, 0)), (577, (-20, 0, 0)), (697, (60, 1, -1))]`:
  shot #1 (`t = 552`) drops P1 `60 -> 20` (`source = 0`), shot #2 (`t = 570`)
  drops P1 `20 -> -20` (`active = 0`, `score[0] = 1`), and P1 respawns at
  `t = 697` (`697 - 577 = 120` updates later, `health = 60`, `active = 1`).
- `audio_events.txt` logs Laser fire `id=398` (`0x004117ab` at ticks `558`,
  `576`), twin Laser beam hits `id=399` x2 (`0x004126d4` at ticks `564`, `577`),
  and destruction explosion `id=364` (`0x0040d3d5` at tick `577`).
- Split-screen `frame_full_000588.ppm` (`orig-2p-dm-laser-kill.png`, SHA-256
  `51244723783805e5e8d029804f98ddbbd5fbdab768c3c55af8917debd885f6c1`) shows P0's
  `1 ST` / `Attack Bonus!` / `PTS: 1` HUD and P1's destruction fireball.
- `tests/fun/fun_mode_session_test.cpp` replays both Level-3 ID-4 Laser shots,
  `60 -> 20 -> -20`, `source = 0`, `score[0] = 1`, `combat_result(0, 1) = 1`, and
  120-update respawn.

## MCR-13 static follow-up: Keep HUD, gameplay RNG consumers, standings ties (2026-12-07)

Provenance: canonical `AsphaltDuell.exe` (SHA-256 `75df2508...`) opened in REA
(Ghidra 12.2). Instruction reads only; no Wine or native run. Observed = read
from the listing; inferred = derived from it.

**Keep HUD denominator (D-22, observed).** `FUN_0043e4c0` (`0x43e4c0..0x43e6ac`)
draws the Keep score only: hundreds digit when `score >= 100` (`0x43e515`), the
tens digit `(score % 100) / 10` in the Keep branch without leading-zero
suppression (`0x43e56b`), the dot sprite, and the ones digit `score % 10`. It
draws no limit, slash or second number. Its only caller is `FUN_0043c390`
(e.g. `0x43ca82`, `0x43cd25`, `0x43d0a9`). `FUN_0043e270` (`0x43c542`,
`0x43c596`, fed by `[this+0x368]`) divides by 100 and 60 and draws a colon
time, so it is the timer, not a limit. The native `hud_draw_fun_score` matches
this layout. The native `" / N"` text (`src/app/native_race_viewer.cpp`,
`fun_hud_text`) is drawn only inside the `MCR_DEBUG_FUN_HUD` branch, so the
shipping pixel HUD has no denominator. D-22 is resolved on this basis.

**Gameplay LCG consumers (`FUN_0044ec20`, state `0x46f1ec`; observed).** The
state word is referenced only at `0x44ec15`, `0x44ec20` and `0x44ec49`. Direct
callers and draw counts:

| Caller | Sites | Draws | Native counterpart |
| --- | --- | --- | --- |
| `FUN_00421920` initial pool | `0x421b78..0x421bd3` (4) | refill attempts | `initial_fun_pickups` |
| `FUN_00422e00` refill placement | `0x422e56..0x422eb1` (4) | 4 per attempt, max 10 | `place_fun_refill` (4 per attempt, max 10) |
| `FUN_00423060` flag placement | `0x42308d` | 1 per attempt, max 20 | `FunFlagWorld::place` (1 per attempt, max 20) |
| `FUN_00419000` coordinator | `0x419254` | start-slot loop | not on Fun path (below) |
| `FUN_00419580` selector | `0x41986a`, `0x41a48d` | frontend slot draws | not on Fun path (below) |
| `FUN_0041b4a0` participant setup | Withdrawn (follow-up 2): REA lists `0x41c120` only as a caller of `0x41b4a0`, not a caller of `FUN_0044ec20` | none | not on Fun path (below) |

Gating on the coordinator selector `[this+0x3034]` (inferred from the branch
compares): `0x419254` runs only for value 6 (`0x419239`); `FUN_0041c220` (and
therefore `FUN_0041b4a0`) only for value 2 (`0x41930a`); the `FUN_0041bfa0`
call in the coordinator is skipped for 3, 7, 8 and 9 (`0x4192b9..0x4192cb`).
In `FUN_00419580`, the `0x41986a` draw and the `0x4198c7` call sit behind a
check that skips values 3, 7, 8 and 9 (`0x41981f..0x41983d`); the `0x41a48d`
draw and `0x41a4ee` call sit behind `0x41a408..0x41a42c`, which skips the same
set; the `0x41a119` call is reached only for values 1 and 5 (`0x419f3a..0x419f44`).
Inferred result: the Fun selectors 7 to 9 consume no participant or selector
draws, so the native consumer set (initial pool, refill, flag placement and
per-tick replacement) is complete for the Fun path.

**Cosmetic stream (observed).** `FUN_0044fcb0` is a separate CRT-style LCG
(`s = s * 214013 + 2531011` on word `0x470c4c`, output `(s >> 16) & 0x7fff`).
Its callers are the spark `FUN_00409650`, the burst `FUN_00410460`, skid
`FUN_0040b460` and the per-tick routine `FUN_004201b0` (`0x420d0c`). It shares no
state with `0x46f1ec`, so it cannot change flag or pickup placement.

**Counts between pickup and capture (inferred).** The +6 and +13 counts fit the
retry loops above: one flag-attempt draw each, and four draws per refill
attempt. This is not an extra consumer. Per-event parity is not established by a
trace.

**Seed source (observed call, name not re-resolved).** The seed call at
`0x41917c` is `CALL dword ptr [0x0045c088]`, executed only when frontend byte
`[this+0x3024]` is zero (`0x41918b`). The earlier trace note identifies this
import as `GetTickCount`, and D-24 (formerly the duplicate D-17 seed-source row) is corrected to say so. This pass did not
resolve the import name (`find_xrefs_to_name` returned `name_not_found`).

**Standings sort (observed, re-verified).** In `FUN_004201b0`, the key array
holds negated scores in the order given by the previous-rank table
`[this+0x41018]` (`0x420735..0x420766`). Each rank position is rewritten at
`0x420a88`. The exchange loop at `0x420a06..0x420a5a` swaps the key and its
participant index only when `key[k] > key[j]` (`0x420a16` `JLE` skip), which
confirms the strict-greater reading. The loop is an exchange sort, not a stable
sort. With three participants of scores 1, 1, 2 in previous order A, B, C, the
original yields C, B, A. The native `stable_sort` in `FunModeSession::standings`
yields C, A, B. Two participants never swap equal keys, so the previous-position order is kept. The initial value of
`[this+0x41018]` is not established, so the tie rule is Open (D-23).

**Cancel while carrying (partly observed).** The earlier Keep possession run
kept one point through Race results and Overall Rating (see the
[pause and cancellation note](MCR-12-FUN-PAUSE-CANCEL.md)). Deathmatch shows zero.
Native `NativeDrivePauseChoice::cancel_race`
(`src/app/native_original_drive_loop.cpp:678`) only sets `race_cancelled`
and stops. It changes neither the score nor the carrier. The original cancel
handler and its carrier state after Cancel were not traced statically in this
pass. Unverified. Traced in follow-up 2 below: the Cancel exit writes no
carrier, score, counter or objective field.

## MCR-13 static follow-up 2: Cancel write-set and gameplay RNG reconciliation (2026-12-07)

Provenance: canonical `AsphaltDuell.exe` (SHA-256 `75df2508...`, checked before
opening) in REA (Ghidra 12.2), read-only. Traces are ignored local files under
`analysis/raw/qa-harness/`: `fun_state.bin` (23 little-endian `u32` per tick,
layout from `analysis/qa_harness/shim/dinput_qa_shim.c`) and
`fun_rng_calls.bin` (5 `u32` per draw: call site, state before, draw count,
state after, value). Reconciliation script: ad hoc, outside the repository.
Observed = read from the listing or a trace; inferred = derived from them.

### Cancel race: what the original writes (goal 1)

**Observed (pseudocode).**

- Race loop `FUN_0041efe0` (`0x41efe0`): when byte `+0x414ad` is set it calls
  the pause handler `FUN_0041f960`. A zero return calls the coordinator's
  vtable slot `+0xc` and returns 0 at once. The coordinator (`FUN_004201b0`)
  does not run again on that pass, so no carrier, score or counter update
  follows the Cancel.
- `FUN_0041f960` has two branches on `DAT_0046f164+0x5e68`. The first (flag
  zero) opens the frontend dialogs with templates `0x8f`/`0x65`. The second is
  the in-race branch: it posts message `0x46b` for each participant, then runs
  the dialog at `+0x2db0` with template `0x85` (the two-button Pause dialog).
  Its results: `1` returns true (resume, matches the observed Ok); `0x430`
  calls `FUN_004231b0(this, 0)`, writes event result 2 and returns false;
  `0x435` clears `+0x413ef` and returns false; `0x51e` writes 4 and returns
  false. **Inferred:** `0x430` is Cancel race, because it is the only false
  branch that rebuilds the standings before Race results, and `0x435` is not
  identified. This corrects the FUNCTION_MAP row, which describes the function
  as a selector-event handler.
- `FUN_004231b0(this, 0)` (`0x4231b0`) writes only the rank flag `+0x41488 = 1`
  and the rank array `+0x4148c[]`. It resets the array to -1, places finished
  participants by finish index `+0x41038`, then unfinished participants with
  flag bit 2 (`+0x2af9c`) ahead of the rest. It writes no score (`+0xaf4`),
  carrier, counter `+0x41458`, pending objective (`+0x41440`, `+0x40fec`,
  `+0x3b708`) or flag object.
- Fun setup `FUN_004229f0` (`0x4229f0`) returns the race-loop result directly
  and makes no post-loop write.

**Native (source, read-only).** `NativeDrivePauseChoice::cancel_race` sets
`race_cancelled` and exits (`src/app/native_original_drive_loop.cpp:678-679`).
It writes no score, carrier or counter.

**Result.** For the carrier, score, counter and objective fields, the original
Cancel exit writes nothing, so the observed "CTF 0 / Keep 1" after Cancel
is the score already accrued at the Cancel. The native exit matches that
write-set. The only original write not reproduced is the rank rebuild
`FUN_004231b0`, which matters only with several participants.
Still unverified: the vtable `+0xc` target (not resolved; it also runs on a
normal finish), and the meaning of result `0x435`.

**Open discrepancy.** In `fun-ctf-carry-expiry-20261207` the car score field
goes from 0 to 1 at tick 500 and stays at 1 to tick 8158. The carrier field
(`0x41440`) stays -1 throughout, and one flag draw occurs at tick 500 (see
below). `MCR-12-FUN-TIME-LIMIT.md` says the score "stayed 0" for the run that
used that prepared state. The wording may refer to another run, or the score
change may come from the prepared injection. Unresolved.

### Gameplay RNG consumers (goal 2)

**Observed call graph (REA `procedure_callers`).** `FUN_0044ec20` has five
direct callers: `0x419000` (coordinator selector init), `0x419580` (selector),
`0x421920` (initial pool, called from `0x41fce0`), `0x422e00` (refill
placement, called only from the coordinator `0x4201b0`) and `0x423060` (flag
placement, called from the coordinator `0x4201b0` and from setup `0x4229f0`).
No caller is `FUN_0041b4a0` or `0x41c120`. The MCR-13 table's participant-setup
draw attribution is withdrawn.

**Observed draw counter.** `FUN_0044ec20` (`0x44ec20..0x44ec56`, 55 bytes)
increments `[0x46f1f0]` on every call (`MOV EDX,[0x46f1f0]; INC EDX; MOV
[0x46f1f0],EDX`). The state update is `s' = s*214013 + 2531011` (LEA chain
`0x44ec2c..0x44ec49`) and the output is `(s' >> 16) & 0x7fff`. The earlier
inventory described the state only, so the counter is new.

**Coordinator triggers (observed, `FUN_004201b0`).** Refill and flag calls are
gated by Fun state `+0x16d8 == 2` (`FUN_004229f0` sets it to 2).

- Refill: the coordinator loops `FUN_00422e00(9)` `[this+0x40fe4]` times, then
  `FUN_00422e00(10)` `[this+0x40fe8]` times, then zeroes both counts. Those
  counts are manager fields: `0x40fe4 = 0x3b70c+0x58d8` and `0x40fe8 =
  0x3b70c+0x58dc`.
- The counts are incremented in the object dispatcher `FUN_0040fcd0`
  (`0x40fcd0`, `this` = manager). Case `0x15` adds one to `+0x58d8` and restores
  health from `+0x904` to `+0x908`. Case `0x16` adds one to `+0x58dc` and calls
  `FUN_0040ed20` (ammo reload). **Inferred:** case `0x15` is definition 9 and
  case `0x16` is definition 10, the native `armor` and `ammo` counts. Mines,
  oil, glue, flag publish (`0x17`), and the other cases contain no
  `FUN_0044ec20` call.
- Flag: `FUN_00423060` runs once after a capture (`FUN_0040edc0` crossing,
  score event 3, sound `0x1a6`) and once after a carrier loss (byte
  `+0x3b708`, `FUN_0040ed70`).

**Trace reconciliation.** The site-level calls (`fun_rng_calls.bin`) show
the initial pool drawing from four call sites (`0x421b78`, `0x421b99`,
`0x421bb6`, `0x421bd3`), one per draw of a four-draw attempt. A refill attempt
drew at `0x422e56`, `0x422e77`, `0x422e94` and `0x422eb1` (last four draws of
`fun-armor-original-retry`, tick 500, `+4`). A flag attempt drew at
`0x42308d`. Per-tick deltas (`fun_state` field 22) for the runs with events:

| Run | In-race draws | Attribution (tick: draws) |
| --- | --- | --- |
| `mcr12-ctf-score-w48-r1` | +1 | capture at 1272 |
| `mcr12-ctf-score-w49-r1` | +1 | capture at 2317 |
| `mcr12-ctf-score-w46-r1` | +5 | refill 1393 (+4); capture 1686 (+1) |
| `mcr12-ctf-score-w43-r1` | +13 | refills 1255, 1872, 2938 (+4 each); capture 3890 (+1) |
| `mcr12-ctf-score-w50-r1` | +12 | refills 837, 2403, 6568; no capture |
| `mcr12-ctf-score-w50-r2` | +8 | refills 2027, 5281; no capture |
| `mcr12-ctf-score-w50-r3` | +4 | refill 1879 |
| `mcr12-ctf-natural-20261207/w44-ctf-run1` | +1 | carrier loss 3954 (flag) |
| `mcr12-route-w51-r4-20261207` | +17 | refills 1474, 2468, 2702, 2722; carrier loss 3117 (+1). After the pickup at 2316 the window is +13 (3 refills + 1 loss) |
| `mcr12-route-w44-r3` | +19 | +8 at 684 (two refill attempts, or two pickups in one tick, not separable); captures 3382, 4599, 6630 (+1 each); refills 3812, 5328 (+4) |
| `mcr12-keep-w44-r1/-r2`, `mcr12-keep-w46-r1` | 0 | Keep pickups and periodic awards draw nothing |
| `fun-keep-carrier-loss-probe-20261204` | +1 | carrier loss 742 (flag) |
| `fun-ctf-carry-expiry-20261207` (prepared) | +1 | tick 500, same tick as the open discrepancy above |

Event ticks lag the draw ticks by 0 to 5 (`score` telemetry records). Pickup
events (`pickup`) carry no draw of their own, so each refill's cause is
attributed from the tick and the sequence, not directly logged. The
`+13` counts in the MCR-13 table are therefore the three refills plus the
flag placement, or the three refills plus the flag placement after a loss.

**Per-event rule (inferred from the table).** Refill attempt = 4 draws; flag
attempt = 1 draw; setup and per-capture flag placements are additional. Weapon
or armor pickups that drive a refill replacement consume +4 each; a capture
or carrier loss consumes +1 each (plus one per rejected flag attempt). The
earlier "+6 (world 45)" has no `fun_state` trace in `fun-candidate-world45`
(telemetry only). It fits 4+1+1 (refill, capture, one flag retry) but is not
verified.

**Native comparison (source).** `FunRefillWorld::replace` (armor, then ammo,
each `place_fun_refill` up to 10 attempts of 4 draws) and
`FunFlagWorld::update`/`place` (capture, carrier loss, and initial placement;
up to 20 attempts of 1 draw) cover every original consumer on the Fun path.
Per-tick parity has not been run, so the consumer set is complete but
unverified per tick. The cosmetic `FUN_0044fcb0` stream (`0x470c4c`) is separate
(D-13).

**Verdict.** The original's consumers on the Fun path are the initial pool,
refill (case `0x15`/`0x16` only), capture flag, carrier-loss flag and their
retries. The earlier "unexplained" +4 is one refill attempt. The
carrier-loss placement (+1) was not previously listed and is observed in
three runs (`w44-ctf-run1`, `w51-r4`, `keep-carrier-loss-probe`). No consumer is missing in native, so no code change follows.
