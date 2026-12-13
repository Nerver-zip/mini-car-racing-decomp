---
title: "Historical handoff notes"
summary: "Retained milestone notes through MCR-14. Reproduction commands and completion claims describe the revisions where they were recorded."
category: handoff
status: historical
tags:
  - handoff
  - history
  - agents
---

# Historical handoff notes

> Archived from the pre-refactor tree. Dates, commands, paths and plans
> below refer to different stages of the project. Use the
> [current handoff](HANDOFF.md) and [code map](ARCHITECTURE.md)
> for present behavior and next steps.

**MCR-14 has a playable single-human Versus route.** Start with the
[seeded CTest](CI.md#seeded-versus-regression) and the
[same-seed comparisons](QA-HARNESS.md#same-seed-versus-comparisons).
The [controller evidence](../analysis/evidence/MCR-14-CPU.md#same-seed-grid-and-rematch-audit)
covers late eight-car grids on course 0, a moving human through results
and a second start with one and seven computers, cosmetic state, pickups
and the Hard course-9 Jumpjet case. Course 4 exercises layer and contact
handling. The [course 30 checkpoint test](../analysis/evidence/MCR-14-CPU.md#v17-simultaneous-checkpoint-crossings)
covers two crossings in one update. The gear comparison covers Nitro, minelaying and slot reuse.
The [results evidence](../analysis/evidence/MCR-14-RESULTS.md#eight-driver-results)
covers CPU spending, finish order and the equal-points rating case.
The [effects comparison](../analysis/evidence/MCR-14-RESULTS.md#crash-and-hud-comparison)
checks eleven complete RGB565 race frames including both explosions.
Native completion on 35 tracks per difficulty is a separate sweep.
Remaining gaps include other course and roster combinations, a natural
long stall, and full scene and audio equivalence. Normal
[Fun setup](../analysis/evidence/MCR-14-MODES.md#fun-modes-and-cpu-eligibility)
constructs only human drivers. Championship remains separate.

The [audit validation](../analysis/evidence/MCR-14-CPU.md#audit-validation)
records V10–V17, 29 local CPU comparisons per preset, 115 native
races and the missing historical projection capture. The
[earlier validation](../analysis/evidence/MCR-14-CPU.md#candidate-validation)
covers V4–V9.
The [readiness checklist](QA-OPPONENT-READINESS.md) links to the
[suite](QA-HARNESS.md#run-a-comparison-suite) and [evidence](../analysis/evidence/QA-STATE-ORACLE.md).
Use case filters while editing. Require unfiltered certification with
the canonical private inputs at handoff. The [equipment matrix](../analysis/evidence/MCR-13-PARITY-MATRIX.md#opponent-readiness-windows)
distinguishes independent grids, prepared writes, isolated x86 blocks
and synthetic controls. These runs cover three moving drivers, shared
shot order and consecutive Keep grids. Natural saturation, all terrain
combinations, player-to-player flag theft and universal bit equality
remain open.

[Local readiness validation](../analysis/evidence/QA-STATE-ORACLE.md#readiness-validation)
passed 74/74 checks. Dev passed 202/203, core 195/197 and Python
315/315. Both presets lacked the historical projection fixture.
Core also disables MSD. Neither exception is a pass. Revalidate
the candidate after any change to the covered behavior.

**MCR-13 combat and equipment parity, merged in PR #23.** Solo Fun Mode runs the local
human as participant 0 through the owner-aware code that `CombatScenario`
uses: front shots carry their owner, rear objects are deployed by it and tested
against every active participant, and attribution records each unblocked cause.
QA fixtures (IDs 1..7, `MCR_QA_FUN_CONTROLLED_PARTICIPANT`) are stationary
targets and never shoot, deploy or steer. Hosted extra participants
(`FunExtraFrontHost`, opt-in through `NativeOriginalDriveLoopOptions::extra_front_participants`,
empty by default) are native-only fixtures with their own front world, trigger,
equipment and rear trigger; their shots and rear objects damage the owner and
the other cars through the production path. A spec may carry a scripted drive
input. Default sessions: no hosted spec and no drive script. The car-to-car pass runs in every Fun sandbox session with equipment (round 17; `MCR_FUN_VEHICLE_COLLISIONS=0` turns it off).

Car-to-car: the Fun drive loop has a pass (`fun_vehicle_collisions`; off by default in the loop options, and set by the race viewer in every Fun sandbox session with equipment, including the QA fixture since round 17). The owner's extents are derived from the model payload and
the purchased levels (`original_vehicle_collision_inputs`, D-30); the `+0xaa8` term is the
nominal speed, not a mass. A purchased Ram-Booster sets `+0xb08` and reaches the routine. A purchased pair
matches the native routine (P1 takes 31 against 7 in the control). Separating
contacts also have a bounded comparison. Scripted scenarios and Xvfb frontend
smoke tests leave high-speed boosted impacts in a live race unverified.

Other observations: a purchased Active armor sets `+0xb09` and `+0xb8c`. Prepared and purchased
mine, oil, glue, EMP-mine and cluster contacts on a non-owner match the native replays
(`analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md`). The garage Ram-Booster and
capacities are static-verified (`analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md`).

Steering (2026-12-08): the original's steer is a full-scale ±1 per key, latched on the 6-tick
poll (`0x447f50`, bindings `0x42a000`). Right steer is now compared on a captured window
(`mcr13-mine-buy-b`, P0 polls 546..623; the full-course replay agrees to 6e-8 over 546..700,
and `combat-scenario` embeds the trace). Reverse and brake are captured on model 0 (curve runs) and on
models 1 to 7 at levels 5/5/5 (round 20, `analysis/evidence/MCR-13-UPGRADE-DRIVE-PARITY.md`), and they match
natively. See `analysis/evidence/MCR-13-PAIR-REPLAY-STEERING.md`. Round 21: the natural car-to-car
sequence (`mcr13-mine-natural-a`) now matches all 143 rows after a per-tick order fix (the car-to-car pass runs after every car's motion and before its boundary contact, as in the Original; `analysis/evidence/MCR-13-NATURAL-CONTACT-ORDER.md`). The Fun drive loop uses the same order (motion, pair pass, contact; headless test `fun-vehicle-collision-pass`, not captured against the original). Tire-5 oil and glue contacts
are covered by the [upgrade drive runs](../analysis/evidence/MCR-13-UPGRADE-DRIVE-PARITY.md).

The [MCR-13 parity matrix](../analysis/evidence/MCR-13-PARITY-MATRIX.md) lists
the observed limits for each weapon, pickup and special. Section 12 tracks
the acceptance criteria. The missile and plasma comparisons below are
examples of bounded checks.

EMP missile impact presentation now uses the locally loaded Original animation banks and observed frame timings. Prepared Original/native vehicle-hit captures use the same target model; eight sampled post-impact target poses and 21 effect records match in the physics-enabled fixture. The opt-in fixture now uses the captured target paint. A captured missing target shadow is now rendered; a captured projectile-smoke depth bias removes the remaining 26 pixels in the first registered target crop. The controlled target body applies its observed impact lean and wheel-byte quantization, and projectile smoke is sorted around both cars. For the same seven ticks, both viewports now match in full: the P1 pre-HUD viewport exactly (0 of 140,800 RGB565 pixels, using the QA-only `MCR_QA_FUN_CAMERA_SUBJECT` diagnostic), and the P0 post-HUD viewport exactly outside three HUD boxes that the native pre-HUD capture omits. Other encounters, Nitro and rear-item frames, and native HUD parity remain open ([full-viewport evidence](../analysis/evidence/MCR-13-FULLFRAME-VIEWPORT.md)). Twenty-four captured EMP sprite draws match the native compositor on their captured backgrounds; effect/car ordering now follows sampled projected depths. Complete scene ordering, the full effect pool and other impact paths remain open ([evidence](../analysis/evidence/MCR-13-MISSILE-VISUAL.md)).

A prepared world-43 Missile now has an Original/native steep-ascent comparison: it follows ground to the 0.75 plateau and is removed by an edge at tick 634, with no mismatches across 302 compared ticks (maximum XYZ error `6.01e-8`). Five Original samples and expiry are pinned in the canonical-asset regression; other paths remain open ([evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-189-missile-climbing-the-world-43-ramp)). Actual Original/native launch and approach frames now show matching captured paint and sampled smoke-pool states; their 60×40 missile regions still differ by 19 and 14 RGB565 pixels, and pickup placements differ ([visual evidence](../analysis/evidence/MCR-13-MISSILE-VISUAL.md#world-43-missile-gameplay-and-model-0-colors-rounds-190197)).

Rounds 22 and 23 add prepared world-47 lateral Plasma and Quantumtorpedo trajectories.
Quantumtorpedo reverses direction at tick 563; a round-24 original predicate trace
confirms its returning self-contact, and the native combat scenario matches health and shot
state within 1.2e-7; [evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-23-quantumtorpedo-on-the-lateral-bank-setup). For Plasma, round 25 also matches the original ground-impact sound request (key 397, tick and position) to the native cue; the original ground expiry at
tick 586 and the telemetry-driven native replay match within 2.1e-7; see
[terrain evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-22-lateral-plasma-capture-and-telemetry-driven-replay).

Round 18 adds a native follower pose probe and re-runs stored collision comparisons; the
vehicle-collision row is verified only for the listed two-car cases. Round 19 adds a
prepared separating contact at speed 1.95 ([evidence](../analysis/evidence/MCR-13-ROUND19-CONTACT.md)). See
[round 18 evidence](../analysis/evidence/MCR-13-ROUND18-NATIVE.md).

Round 26 observes an EMP vehicle-impact cue followed by the weapon-6 sweep cue; the
owner drive loop sends them in that order for this case. Following the round-27 static
review, round 28 records per-slot impacts and swap-and-recheck sweep requests in native order.
Round 29 compares six same-tick Swarmer impact requests against the Original; synthetic
tests cover mixed impacts and simultaneous sweeps. Round 30 confirms three prepared simultaneous EMP sweep requests against the Original.
Round 68 matches two same-tick oil-frame/projectile-impact RNG pairs and ten impact cues in a prepared two-car replay ([evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-68-same-tick-oil-and-machine-gun-impact-rng-ordering)). Round 67 compares two prepared oil/glue cosmetic RNG frame draws and routes them through the shared native stream ([evidence](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md#15-oil-and-glue-frame-draws-round-67)); other RNG consumers, maximum-index rendering and original/native pixels remain unverified. Round 66 records initialized rear-item animation definitions and routes independent mine/EMP-mine frame counters to the native viewer ([evidence](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md#14-rear-object-animation-counters-and-fuse-flags-round-66)). Rounds 63–64 match Plasma and Quantumtorpedo reflections at one prepared banked world-47 boundary; edge identity and broader terrain remain open ([evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#rounds-6364-matched-plasma-and-quantumtorpedo-reflection-at-a-banked-boundary)). Rounds 54–58 reproduce rear-object bucket order and the original candidate-window latch in prepared two-mine cases; round 62 confirms that model 4's wider bounds arm both mines where model 0 arms only one. Other models and boundaries remain open ([evidence](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md#12-model-dependent-rear-candidate-window-round-62)). Round 53 matches one prepared airborne machine-gun boundary crossing and later ground expiry ([evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-53-airborne-machine-gun-boundary-and-ground-expiry)). Round 52 fixes muzzle yaw timing for one prepared airborne Plasma shot and matches its boundary crossing; other changing-yaw cases remain open ([evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-52-airborne-plasma-edge-crossing-and-muzzle-yaw-timing)). Round 51 compares Plasma and Quantumtorpedo in the same prepared two-driver world-47 slope setup: Plasma expires on rising ground at tick 601 while Quantumtorpedo climbs and later reflects; both native traces match within their stated bounds ([evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-51-matched-plasma-and-quantumtorpedo-slope-setup)). Round 50 traces low-health cosmetic RNG calls and matches the full seeded ten-impact machine-gun sequence; the later local and controlled-target plume draw has bounded in-game comparison, while full-scene parity and other RNG consumers remain open ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#in-game-plume-rendering-round-123)). Round 48 matches one prepared machine-gun boundary expiry and key 388 using the recorded RNG state ([evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-48-machine-gun-boundary-impact-variant)). Round 47 routes machine-gun impact variants through the separate cosmetic RNG; six seeded original requests match, while other RNG interleavings remain open ([evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-47-machine-gun-impact-variants-and-shared-draws)). Round 46 matches a purchased Missile hit on a scripted moving target, including the impact cue ([evidence](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-46-purchased-missile-against-a-moving-target)). Round 45 matches a prepared world-47 Quantumtorpedo crest ascent, plateau reflection and later descent ([evidence](../analysis/evidence/MCR-13-TERRAIN-COVERAGE.md#round-45-quantumtorpedo-crest-and-boundary-reflection)). Round 44 matches health, protection and the shield/spark requests for one purchased Ram-Booster collision against prepared protection ([evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-44-protected-collision-with-a-purchased-ram-booster)). Round 43 routes rear-mine and vehicle-collision shield requests for hosted victims; original mine cue positions match ([evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-43-rear-and-collision-shield-request-routing)). Round 42 matches the shield sound request for a purchased Missile blocked by purchased P1 armor and routes projectile shield cues for any participant ([evidence](../analysis/evidence/MCR-13-COMBAT-PRESENTATION.md#round-42-ordinary-missile-shield-cue-on-a-hosted-target)). Round 41 captures a purchased EMP missile against purchased P1 Active Armor: the native state and ordered impact, shield and EMP cue requests match the Original ([evidence](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-41-purchased-active-armor-against-a-purchased-emp-missile)). Round 31 also matches one prepared mixed ground/vehicle cue sequence against the Original. Round 32 captures a garage-purchased standard mine with a prepared owner return: 30 self-damage and removal match the native pair replay across 142 rows; natural returns and lethal self-attribution remain open ([evidence](../analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md#round-32-purchased-standard-mine-prepared-owner-return)). Round 40 confirms that a purchased EMP mine deals 10 damage before a prepared P1 shield blocks the EMP effect ([evidence](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-40-prepared-active-armor-against-a-purchased-emp-mine)). Round 39 confirms that a prepared P1 Active Armor charge blocks a purchased mine and is consumed ([evidence](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md#round-39-prepared-active-armor-against-a-purchased-standard-mine)). Round 38 captures a purchased Laser fire and prepared Ammo Up refill, matching the native contact and positional cue. Round 37 confirms one prepared Armor Up health/latch contact and fixes its native positional cue ([evidence](../analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md#round-37-prepared-armor-up-latch-and-positional-cue)). Round 33 confirms the existing purchased stationary Jumpjets capture through descent, rebounds and final landing, including all 202 recorded ground-contact states; one moving flat-ground landing and prepared uphill and downhill landings also match; other configurations remain open ([evidence](../analysis/evidence/MCR-13-SPECIAL-ACTIVATION.md#round-36-purchased-jumpjets-on-a-downhill-ramp)).
Broader mixed cases and live callback verification remain open.

Laser presentation: the native viewer now renders the recovered subtype-4 Laser quad using pinned local effect tables, generated RGB565 palette, shot-angle transform, and native course visibility; an approximate fallback remains when the tables or quad are unavailable. Original draw buffers match for two prepared headings when supplied original screen origins; in the occluded case the native run builder matches 816 captured visibility decisions at tick 514. The native world-to-screen helper also matches 10 captured top-view shot origins with recorded camera and projectile state; full-frame alignment is not yet proven; compare actual in-game frames, other cameras and orientations before claiming pixel parity. See [Laser evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#native-quad-integration-and-course-visibility-comparison).

Aligned Laser gameplay: the original scene list places one Laser before the local car and one after it. Native subtype-4 depth ordering and the original non-realistic course-colored shadow now produce 0 RGB565 mismatches in all five sampled 61×41 Laser regions and a first-frame 120×80 car-and-Laser region for one prepared pose; full scenes still differ in participants and HUD. Other shadow settings, courses, camera angles and scene objects remain open ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#original-solid-shadow-and-aligned-laser-frames-rounds-108110)).

Comparable combat frames: the r103 fixture fired four updates too early. With corrected fixture timing, three original/native Quantumtorpedo projectile states, cameras and 30×30 in-game RGB565 regions match; 8-bit expansion differs by at most one level. Full scenes still differ in participants and HUD ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#aligned-gameplay-projectile-comparison-round-104)).

Weapon sprite compositing: 15 original Quantumtorpedo draws match native RGB565 output with captured original backgrounds and screen positions; the native Plasma and Quantumtorpedo sprites now apply layer-sensitive course visibility. Two prepared occluded original Quantumtorpedo draws also match the native course runs and sprite output using captured original camera and background; broader geometry and full-scene ordering remain open ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#original-occluded-quantumtorpedo-draws-round-102)).

Quantumtorpedo presentation: a purchased original shot cycles through the six effect-23 sprite frames according to remaining lifetime; nine captured scene entries verify the sequence and wrap. Native uses the local sprite bank and matching frame rule; pixel, occlusion and full-scene parity remain unverified ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#quantumtorpedo-sprite-animation-round-100)).

Plasma presentation: a purchased original world-41 shot selects subtype 1 and DAT 357 effect 21, a one-frame blue-white sprite. Native now displays that asset; original sprite-output pixels, visibility and full-scene alignment remain unverified ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#plasma-sprite-presentation-round-99)).

Laser impact presentation: an original source trace and x86 identify the target car's render-position field as the fireball spawn anchor. Native stationary QA targets now use that anchor. At four and nine updates after one prepared elimination, the fireball visible bounds match, but 406/5600 and 420/5600 RGB565 pixels in the corresponding 80×70 regions still differ; full scenes, moving targets and other effects remain open ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#original-fireball-source-and-native-target-anchor-rounds-114116)).

Disruptor presentation: a purchased original shot and native model-2 shot now match positions, directions and lifetimes for five prepared frame pairs. Their 61×41 projectile regions match in RGB565; the first frame's 130×80 car-and-shot region also matches. Full scenes differ in participant count and HUD; other poses and impacts remain unverified ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#state-aligned-disruptor-gameplay-frames-round-112)).

Deathmatch elimination banner: a prepared original Laser kill sets the attacker event-1 timer to 180 and combo to 1; native session state and HUD now show `Attack Bonus!` at the same four-tick elimination offset. Multi-kill and broader mode cases remain open ([evidence](../analysis/evidence/MCR-13-LASER-PRESENTATION.md#deathmatch-elimination-banner-timing)).

Rounds 77–78 expose and fix the prepared Armor Up/mine gameplay ordering: the shared pickup/rear pass now matches P1 health 30. Round 209 moves the flag and static course records into the shared pass and pool (see [section 21](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md#21-static-course-objects-and-flag-contact-order-round-209)); the same-tick course and rear-mine cue order and the cue tick base remain open under D-36 (round 211: one natural course-oil contact matches the Original's tick and positions) ([evidence](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md#17-shared-pickup-and-rear-contact-order-round-78)).

Round 75 corrects projectile-before-rear-contact ordering in the drive loop and `CombatScenario`; a prepared simultaneous protected Missile/mine case now matches the original health, protection and individual cue requests (round 76) ([evidence](../analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md#round-75-projectile-and-object-pass-ordering)).

Round 74 shares the original-derived candidate window and bucket order between rear objects and pickups; native pickup ordering is synthetic-tested, and cross-kind shared-pool ordering remains open ([evidence](../analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md#round-74-pickup-candidate-window-and-bucket-ordering)).

Round 73 captures a prepared P1 Armor Up contact (20 to 60 health) and matches that contact in a two-participant native fixture; contention and natural collection remain open ([evidence](../analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md#round-73-prepared-second-participant-armor-up-contact)).

Round 71 passes all configured participants to initial and replacement pickup placement, following the original's participant proximity loops; round 72 also routes collection to controlled participants; its original runtime comparison remains open ([evidence](../analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md#round-71-participant-aware-pickup-placement)).

Rounds 69–70 match purchased Homing flights with a moving and a parked opponent: the first misses with an inferred target change, and the second hits the moving opponent while the parked opponent remains undamaged ([evidence](../analysis/evidence/MCR-13-HOMING-MULTI-TARGET.md)).

**Latest combat verification.** The signed damage timer runs during inactivity
and respawn clears the last source. A purchased two-car control now agrees through
destruction at tick 652 and respawn at 772. R225 reaches zero health and stays
active. R228 separately records a lethal owner Clustermine and a one-point
Deathmatch penalty with prepared health, score and poses. R219 fires Homing at
510, after the other driver's Swarmer volley at 504. R226 records a Missile
hit and a prepared Ammo Up contact restoring purchased Active Armor.
[Damage evidence and replay commands](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md)
cover nine runs and 2,092 ticks, including R20 source replacement after expiry.
[R229](../analysis/evidence/MCR-13-UPGRADE-DRIVE-PARITY.md#r229-purchased-armor-and-respawn-on-world-46)
adds two 420-tick windows for an upgraded Micro on a world-46 hazard.
The 11 comparisons cover 2,932 ticks. The 80 and 160 health cases
restore their respective maxima after 120 inactive updates.
The [terrain matrix](../analysis/evidence/MCR-13-TERRAIN-SLOPE-MATRIX.md)
has 109/120 observed cells. The 57 world-43 replays use recorded vehicle states.

**Remaining combat research.** The [isolated E3 blocks](../analysis/evidence/QA-STATE-ORACLE.md#isolated-damage-and-credit-branches)
exercise the attribution cutoff and type-2 hazard. Natural reproductions,
shared-pool saturation, further equipment combinations and presentation
remain separate follow-ups. See the [parity matrix](../analysis/evidence/MCR-13-PARITY-MATRIX.md)
and [equipment inventory](../analysis/evidence/MCR-13-EQUIPMENT-INVENTORY.md).
The world-40 entry fault and airborne rear-deployment restriction still
block eleven terrain cells.

## Current implementation

- Native lifecycle smokes (2026-12-07, isolated Xvfb, no new original traces):
  Deathmatch and Keep time-limit finishes and Capture timed finish each reach
  results, overall rating and Fun tracks, and the next track launches from
  there. Esc during countdown while carrying a flag (pickup at countdown tick
  120, QA pause logged at tick 201 in stage 1) cancels to results with score 1
  (Keep) or 0 (Capture), then rating and tracks. The original's countdown-Esc
  carrier state is not compared. `fun-flag-world` now documents the original
  same-update teleport sweep (`MCR-12-FUN-NATURAL-PICKUP.md`, run
  `20261207T031041Z-2470061`): native scores 1 and relocates in one update, the
  same result. The QA objective fixture cannot show it because it resets probe
  history after its teleport. Keep limit: stored `value x 10` matches the
  static multiplication; see DEVIATIONS D-22. Deathmatch results now show
  credited eliminations in the kill column (D-21).
- Repeated-launch and consecutive-match CTF world-41 runs
  (`20261206T211747Z-2084631`, `20261206T212313Z-2091750`) confirm `0x4191a7`
  seeds `0x46f1ec` from `GetTickCount()` once at launch, varying initial flag
  XYZ across fresh launches and advancing `0x46f1ec` without re-seeding across
  consecutive matches. The same consecutive run also confirms the CTF
  two-button Pause -> Cancel race -> Race results -> Overall Rating -> Fun
  tracks route. The native RNG lifetime is now one process-level stream
  (`simulation::FunGameplayRng`): seeded once at the first Fun launch, then
  continued by every race, in-race restart and mode switch. The consecutive
  session test in `tests/fun/fun_mode_session_test.cpp` (`Deathmatch -> CTF -> Keep ->
  Restart`) does not exercise the RNG stream; RNG continuity is covered by
  the asset-gated lifecycle block in `tests/fun/fun_objective_candidates_asset_test.cpp`
  and the seed-once check in `tests/fun/fun_objective_candidates_test.cpp`.
  See [candidate evidence](../analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md#repeated-launches-and-consecutive-matches)
  and [pause evidence](../analysis/evidence/MCR-12-FUN-PAUSE-CANCEL.md#capture-the-flag-pause-and-cancellation).

- The Fun HUD now implements x86-verified Keep the Flag `PTS: X.Y` decimal
  scoring (`0x43e5e3..0x43e6a2`, DAT `225` at `+14y`), the 9-pixel 5x5 blue `x`
  minimap flag marker (`0x43d340..0x43d447`, `0x001b`/`0x001f`), the 1-player
  minutes-limit timer position `(500, 44)` (`0x43c0d8..0x43c0df`), and the
  `FUN_0043d5a0` / `FUN_0043fdd0` stacked banner pipeline (`Attack Bonus!` DAT
  `236` + combo `2..9` `x` DAT `224`, `Armor up!` DAT `239`, `Ammo up!` DAT
  `234`, 180-tick `0xffb000 -> 0xffffff` fade, `219`-pixel cap).
  `time-trial-hud` unit tests and world-41 Capture/Keep/repair/ammo frontend
  captures pass; multiplayer HUD layouts remain open. See
  [Fun HUD evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#fun-mode-hud-layout-keep-decimal-score-and-minimap-flag-marker).

- Isolated zero-injection Wine captures also close three further Fun gaps:
  (1) **Countdown Escape** (`20261206T223221Z-2175561`, `293` pre-green ticks):
  Escape during countdown opens the 2-button **Pause** dialog and **Cancel
  race** routes through **Race results** -> **Overall Rating** -> **Fun
  tracks** (`orig-countdown-esc.png`), matching native; (2) **Natural garage
  Nitro & empty-weapon click** (`20261206T223935Z-2183425`, Model 3): firing
  an empty Laser logs `id=414` at `0x40b12e` and activating bought Nitro logs
  loop `380` (`flags=0x00000020 gain=255 hz=22050`) for ticks `504..539`
  (native Nitro `380`, EMP `415`, and empty-weapon `414` implemented and
  `audio-clip` tested); (3) **World-43 Keep `15` uninterrupted periodic
  awards** (`mcr12-keep-world43-uninterrupted`, `course_id=43`): natural pickup
  at tick `547` followed by 15 uninterrupted periodic awards to `score=16`
  (`PTS: 1.6`, exact `241`-tick cadence). Remaining worlds 44–51, multiplayer HUD/ties,
  and moving-target multi-weapon combat remain open. See
  [pause evidence](../analysis/evidence/MCR-12-FUN-PAUSE-CANCEL.md#countdown-escape-and-cancellation)
  and [Fun evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#world-43-keep-the-flag-and-uninterrupted-13-periodic-awards).

- Two additional isolated zero-injection Wine captures close the natural
  `Ammo Up` drive-over and 2P ID-4 Laser combat gaps:
  (4) **Natural drive-over `Ammo Up`** (`mcr12-natural-ammo-up`, world-41 CTF,
  Model 0 Micro): naturally equipped `weapon0_id = 1` fires (`1 -> 0` at tick
  `372`), then drives over active `defn = 10` slot `13` at tick `552`
  (`weapon0_ammo: 0 -> 1`, `audio_events.txt` `id=419`/`id=423`, `Ammo up!`
  banner in `orig-natural-ammo-up.png`);
  (5) **Natural 2P Deathmatch ID-4 Laser kill** (`20261207T010353Z-2318028`,
  world-41 Deathmatch): Level-3 ID-4 Laser destroys P1 in two aligned trigger
  pulls (`60 -> 20` at tick `564`, `20 -> -20` at tick `577`, `source = 0`,
  `score[0] = 1`, exact `120`-tick respawn at tick `697`, `id=398`/`399`/`364`
  audio, `Attack Bonus!` split-screen frame `orig-2p-dm-laser-kill.png`), with
  a matching deterministic regression in `tests/fun/fun_mode_session_test.cpp`.
  Narrow open items remain: natural 2P/multiplayer EMP slowdown, natural
  weapon-ID-8 multi-hit persistence, non-default multi-level garage upgrade
  matrices, and worlds `44–51` runtime samples. See
  [natural Ammo Up & Laser evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#natural-drive-over-ammo-up-collection-zero-state-injection).

- A natural two-participant original Deathmatch run (`20261206T204933Z-2050161`,
  zero state injection, `FUN_DUEL_POSE_TRACE=1`) purchased ID-3 Missiles in the
  garage and hit a stationary second participant twice via keyboard driving:
  health `60 -> 20` (`source = 0`, tick 569), then `20 -> -20` (`active = 0`,
  `score[0] = 1`, tick 581), with respawn 120 updates later (tick 701,
  `health = 60`). A deterministic native regression in
  `tests/fun/fun_mode_session_test.cpp` replays both shots, attribution, scoring,
  combat matrix `[0][1] = 1`, and 120-update respawn. Moving targets, additional
  weapons, and multi-player result screens remain open. See
  [natural duel evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#natural-two-participant-deathmatch-missile-kill-and-respawn).

- A purchased Jumpjet charge is consumed and restored by a prepared Ammo Up contact in one original and one native Capture session; both request sounds 366, 419 and 423. The contact was position-prepared, and the original runner returned 1 on deliberate shutdown after capture. Other extras and natural collection remain open. See [Jumpjet refill evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#purchased-jumpjet-ammo-up-restoration).

- Fun races now use the selected garage motor, tire and armor levels instead of Time Trial defaults. An original bought-car capture and native garage smoke agree on the one-level motor/tire/armor setup, one Jumpjet charge and its HUD region; a prepared stock-car Nitro replay matches twelve XY/velocity samples through a barrier collision and reactivation. A second original/native run matches fourteen samples of upgraded-car acceleration, purchased Jumpjet use and post-landing motion. Other levels, models and trajectories remain open. See [purchased setup evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#original-purchased-upgrades-and-jumpjet-startup) and [Nitro motion evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#nitro-trajectory-and-fun-garage-upgrade-levels).

- Jumpjet has a bounded grounded activation, vertical velocity and sound path. A prepared world-41 original run confirms airborne suppression and two activations; a native garage smoke matches four airborne motion samples and the count-one HUD region. Purchased stationary and moving flat-ground arcs and one prepared uphill arc match continuously through landing in the first car; other cars, slopes, particles and presentation remain open. See [Jumpjet evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#prepared-jumpjet-activation-and-vertical-motion).

- Nitro has a bounded native activation and status-strip path. A prepared original world-41 run confirms two activations and the active-boost guard; a native garage smoke matches its count-one HUD rectangle. Other trajectories, original purchase and audio remain open. See [Nitro evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#prepared-nitro-activation-and-status-strip).

- Rear cluster mine has a bounded native path: prepared original runs establish 40 damage on mine contact, an eight-projectile timed split, and one 20-damage fragment self-hit with sound 409. Native world-41 replay matches the first two fragment trajectories at five samples through tick 649 and the prepared hit; three prepared world-41 fragment reflections also match sampled positions, directions and lifetimes; other worlds, repeated reflections, natural/opponent interactions, simultaneous removals and original presentation remain open. See [cluster evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#cluster-fragment-trajectory-and-prepared-owner-impact).

- Rear EMP mine now has a bounded native path. A prepared original owner hit confirmed 10 damage, removal and electronics mask 1/counter 360; native fixtures cover that outcome, protection and action suppression. Natural/opponent hits, expiry-edge behavior and original presentation remain open. See [EMP-mine evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#rear-emp-mine-placement-and-prepared-owner-contact).

- Rear glue now has a bounded native path: a prepared original owner return activated the glue flag, retained the object and requested sounds 412/413; portable and synthetic-profile frontend fixtures cover that case. Natural/opponent contact, moving grip and original appearance remain open. See [glue evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#rear-glue-placement-and-prepared-owner-contact).

- Rear oil now has a bounded native path: a prepared original owner contact held recovery at 180 without consuming the oil, and native unit plus garage/race tests cover this sequence and sounds 410/411. Natural/opponent contact and original oil presentation remain open. See [oil evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#rear-oil-placement-and-prepared-owner-contact).

- Prepared original rear-mine traces record two placements and a separate owner return that removes the mine, reduces health 60 to 30 and requests sound 409. The native Fun loop now samples the configured rear key on a six-tick grid and supports standard-mine ammunition, placement, prepared owner contact, attribution and sound requests. Synthetic-profile scripted and physical-key garage/race smokes pass; the red marker is temporary and natural/opponent contacts, shared-pool behavior, effects and other rear equipment remain open. See [rear-mine evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#standard-rear-mine-prepared-placement-and-bounded-portable-model).

- The Fun status strip shows all three front slots and the installed rear item with live ammunition. Five prepared original rear-ID captures match their DAT icons and count frame, and one native/original standard-mine region matches all 384 RGB565 pixels. Other extra-equipment states, live rear Ammo Up presentation and other original states remain open. See [rear HUD evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#rear-weapon-status-strip) and [front HUD evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#front-weapon-status-strip).

- Protection blocks now request positional sound 416. A prepared original Disruptor self-hit logs one request at the block position; a native prepared Laser smoke verifies the request. Natural hits, environmental audio and audible mixing remain unverified. See [protection audio evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#protection-block-sound).

- A prepared original Missile self-impact changes health 60 to 20, attributes source 0 and removes the shot; a native fixture matches those fields. A prepared canonical-world replay matches pre-impact projectile XYZ and post-impact Y velocity within `1e-5`; other velocity components and natural impacts remain open. See [Missile evidence](../analysis/evidence/FUN-MISSILE-ACCELERATION.md#prepared-original-self-impact).

- A prepared original Disruptor self-impact reduces health 60 to 20 and leaves both projectiles active with their participant mask set; a native fixture matches the bounded outcome. Opponent hits, repeat original intersections and audible/visual effects remain open. See [Disruptor evidence](../analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md#prepared-original-self-impact).

- Flag scoring requests sound 422 for Capture and 424 for periodic Keep. One prepared original Keep run records 424 on its scoring tick; Capture is supported by pinned instructions and native fixtures only. Audible parity and intermediate ordering remain open. See [score sound evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#flag-score-sound-requests).

- A prepared canonical world-41 replay follows a natural destroyed Keep car through all 119 inactive updates and its first post-activation physics step. XY/velocity match within `1e-6` and health exactly while inactive; respawn XY/Z/yaw/pitch match within `1e-6`. Original wheel anchors and edge identity were not traced, and other worlds and vehicle fields remain open. See [Keep collision evidence](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md#natural-respawn-position-sample).
- A carried Keep flag now remains with the inactive vehicle for the request update and is replaced on the following update, matching carrier/score/counter samples from one prepared original trace. A separate natural trace observes the same loss timing; damage and respawn-pose parity remain open. See [loss evidence](../analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md).
- Capture crossing is evaluated before carrier loss with pre-destruction probe samples, as supported by x86 ordering. A native fixture checks the simultaneous inactive-car boundary; no original runtime capture of that boundary exists. See [Capture ordering](../analysis/evidence/FUN-MODE-RULE-STATIC.md#capture-crossing-and-destruction-ordering-static).
- A prepared original Keep contact and destruction in one update retains the pickup point, then loses the flag on the next update. Native contact staging and a bounded fixture reproduce carrier, score, active state and counter; natural fatal hits and other modes remain unverified. See [same-update evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#prepared-flag-contact-and-destruction-in-the-same-update).
- The solo Fun HUD draws the original first-place digit and suffix. One natural original CTF screenshot and one native screenshot have the same rank-overlay bounds and 418 shared thresholded green pixels (one original-only); multiplayer positions and full-frame parity remain unverified. See [Fun HUD evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#limit-selection-countdown-and-standings).

- Successful Ammo Up and repair replacements request original sound resource 423 at the replacement XY. Prepared native frontend fixtures verify the event; original effect-allocation failure, audio timing and attenuation remain unverified. See [pickup evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#pickup-replacement-ordering-and-destruction).

- Ground-following projectiles use the original six-count owner immunity and approach the selected surface at the instruction-derived speed. A canonical world-41 Missile replay matches original Z and immunity through ticks 504–569 and expires at the original edge tick 570. Other terrain, airborne launches and exact contact state remain unverified. See [Missile evidence](../analysis/evidence/FUN-MISSILE-ACCELERATION.md#ground-following-and-owner-immunity).

- Homing missile ID 1 now has a bounded native target-selection and steering path supported by pinned instructions. A prepared one-player original launch matches seven native no-target samples; an injected three-target geometry matches seven original guidance samples; a native synthetic-profile garage/fire smoke passes. Natural target acquisition and pursuit, impacts, other geometries and x87 boundary behavior remain unverified. See [homing evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#id-1-homing-missile-static-target-selection-and-solo-launch).

- Quantumtorpedo (ID 7) has a bounded native projectile path using the captured six-second lifetime and reflection flag. A prepared stationary original launch matches native XY, direction, speed and lifetime at five samples through one observed direction change; a prepared self-hit matches health 60 to -40, source and projectile removal. Native garage purchase/fire passes with a synthetic profile. Original garage purchase, Z, edge identity, moving launches, natural/opponent impacts and presentation remain unverified. See [Quantumtorpedo evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#id-7-quantumtorpedo-prepared-launch-and-reflection).

- Swarmer (weapon ID 5) consumes one round and emits six directionally spread, accelerating projectiles. One stationary original run prepared the slot and ammunition; all six native positions and directions match its ticks 504 and 510. A second prepared original self-hit and native fixture match the aggregate health 60 to -60, source and removal; the native garage purchase/fire smoke passes. A garage-bought volley against a parked opponent and a prepared six-impact sound-request sequence are observed; moving launches and audible presentation remain unverified. See [Swarmer evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#id-5-swarmer-prepared-launch).

- Prepared original Deathmatch destruction at countdown tick 100 increments the self-result matrix before green. The native self-result guard now permits this case; other lap-field states and natural pre-green destruction remain unverified. See [result attribution evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#deathmatch-results-matrix-and-self-destruction).

- Accepted environmental self-damage and below-heightfield destruction now update Fun combat attribution before projectile processing; protected hazard hits do not replace the prior source. A native lethal hazard fixture reaches the self-result matrix. One target-guided original Keep run observes self-attribution with damage and clears it on respawn, but its damage caller and the original environmental matrix outcome are not isolated. Full eligibility guards remain unverified. See [penalty evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#deathmatch-penalty-latch-static-writer).

- Fun destruction clears protection and the electronics mask immediately. A prepared original destruction and the native lifecycle fixture both reach zero for these fields and use a 120-update inactive interval; the electronics counter and full state/pose are not compared at the same update. See [destruction evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#shared-destruction-and-respawn-path).

- Deathmatch consumes the self-damage penalty once at destruction across local, hosted and controlled participants. Prepared Laser and Clustermine self-kills each reduce one point to zero. Below-heightfield destruction clears the latch. Environmental protection audio, finish guards and natural scoring still need runtime comparisons. See [damage and attribution](../analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md).

- Pickup contact and replacement now surround native vehicle destruction processing, following the order in the pinned original instructions. The original destruction burst uses RNG state `0x470c4c`, distinct from pickup placement state `0x46f1ec`; other intervening effects and simultaneous collection/death remain unverified. See [pickup ordering evidence](../analysis/evidence/FUN-MODE-RULE-STATIC.md#pickup-replacement-ordering-and-destruction).

- ID 6 EMP-Missile now has a bounded native projectile and electronics path. The original stationary launch matches ID-3 XY and speed at ticks 504–510; one prepared original self-hit confirms damage 10, bit-1 counter expiration and the XYZ impact velocity within `1e-5`; a second prepared self-hit confirms synthetic protection consumption without an EMP mask. Exact x87 boundaries, natural hits and presentation remain unverified.

- Original solo Deathmatch and prepared-possession Keep captures show a two-button pause and Cancel race → results → overall rating → Fun tracks; Keep preserves its one point through both panels. The native Fun flow follows that route. CTF and other cancellation states remain unverified; see [pause evidence](../analysis/evidence/MCR-12-FUN-PAUSE-CANCEL.md).

- All 11 Fun selector entries map to DAT worlds 41-51. Deathmatch, Capture
  the Flag and Keep the Flag launch from the English frontend on all 11 worlds:
  33 one-human, offline combinations.
- Fun sessions reuse the native course, vehicle, collision and object systems.
  The same app process returns to the selector for another session.
- Objective samples now consume their decoded face-grid cell references in
  source order, preserve duplicate references and skip cells over 400 entries;
  native asset tests compare every cell on worlds 41–51 with the decoded
  payload. Original CTF hooks captured all eleven ordered compact candidate
  lists, and native counts plus FNV-1a digests match for worlds 41–51. The
  world-51 hook and course snapshot were captured, but its wrapper exit status
  was not recorded; the read-only media hashes were checked again afterward.
  A world-42 RNG trace also matches the observed seed, all 28 initial pickup
  placements, 132 intervening draws and the first selected flag position.
  Other tracks/modes, expanded position/layer across the candidate set, boundary
  arithmetic, all objective retries and most later replacement placements
  remain open. A natural world-41 Keep-loss sample also matches its recorded
  replacement XYZ when replayed from the captured pre-loss RNG state; that run
  did not trace the call site. See
  `analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md`.
- Capture and Keep use objective contact, carrier/capture state, scoring and
  replacement logic. One isolated target-guided original world-41 CTF run
  naturally picked up the flag at tick 615, scored on a capture at tick 922,
  and relocated it. Five target-guided Keep runs picked up naturally; the
  fifth recorded thirteen natural periodic awards through tick 4,134 after
  pickup at tick 1,002. A separate bounded original run prepared score 14 after
  an original pickup and observed the next periodic award at tick 740 (counter
  0 at 739, then score 15/counter 240); this is a prepared score baseline, not
  a naturally earned fourteenth award. A natural boundary-targeted loss then
  cleared the carrier and replaced the objective on the next update; the car
  became active with health 60 exactly 120 updates after its first inactive
  sample. The native flag test now repeats fourteen sampled scoring intervals
  and checks score preservation on carrier loss; a canonical-asset replay
  matches one natural loss replacement from the recorded RNG pre-state and car
  pose. The vehicle lifecycle test checks the 120-update respawn. These tests
  do not replay a full driving trajectory; the natural run did not trace the
  placement call site. An uninterrupted natural award beyond the thirteenth,
  damage-caller details, other causes/worlds and broader shared-RNG parity
  remain unverified.
- Deathmatch keeps an attacker/victim results matrix and score events. Offline
  solo play has no opponent and does not invent eliminations. A bounded,
  prepared two-participant comparison exercises one original credited hit.
- The native projectile world enables weapon IDs 0 (machine gun), 1 (homing missile), 2 (Plasma),
  3 (Missile), 4 (Laser), 5 (Swarmer), 6 (EMP-Missile), 7 (Quantumtorpedo) and 8 (Disruptor). Original Laser and machine-gun shots have bounded
  firing/trajectory captures. ID-2's captured definition selects one shot,
  30 damage, 4.5 speed, a 480-tick initial lifetime and boundary reflection;
  a synthetic-edge unit test and native garage smoke exercise that path. ID 3
  uses the captured zero-spread, non-homing row. Its launch scalar is the
  horizontal-velocity magnitude plus one, then acceleration adds 10 per
  second up to 7.5. The first implementation incorrectly used orientation;
  an original world-41 shot showed planar velocity `(0,0)` with orientation
  approximately `(0,1)`. The native regression now matches direction,
  position, speed and lifetime for the first seven original projectile samples
  at ticks 504–510. A second run's post-call edge hook sees slot 0's signed
  lifetime change from 32701 to -1 inside `FUN_00412ad0` at tick 570, when the
  active count falls from one to zero. The route wrapper rejected the first
  redundant intro click, but all subsequent clicks completed and the race
  traces were captured. The follow-up hook records post-call XYZ
  `(5.482646465, -0.225300953, 0.0299999993)`; pinned x86 rewinds the shot to
  the segment-edge intersection before the contact-state helper. The canonical
  world-41 replay matches edge tick and XY, and the integrated replay now matches
  original Z through tick 569; exact 3D contact state remains open. Face identity, natural or opponent impact and broader damage remain
  unknown. A frontend fixture also buys ID 3 on world 41 and verifies one
  consumed round and one integrated native projectile. The captured ID-8 row
  and pinned x86 support a bounded Disruptor path: two accelerated shots,
  participant hit-mask tracking and persistence after a vehicle hit. Native
  explicit-target tests and a garage-fire smoke cover that path. An original
  stationary Streetcruiser shot matches both native projectile slots at ticks
  504–510. Both original edge-handler expiry ticks and XY positions match a
  native canonical-world replay; original selected edges and vehicle impact
  remain unobserved. An original Plasma run now
  records a direction change at tick 560 with the shot still active. A native
  world-41 asset regression matches four samples around launch and that change.
  A follow-up pre/post hook observes the direction change inside
  `FUN_00412ad0`; a second follow-up captured all nine candidate faces.
  Native world-41 candidate collection matches all nine vertex triples in
  their captured order, and the native
  segment query selects face 89, edge 1, which is among those candidates. The
  original selected edge remains unknown. See
  `analysis/evidence/FUN-PLASMA-EDGE.md`,
  `analysis/evidence/FUN-MISSILE-ACCELERATION.md` and
  `analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md`.
- A bounded headless menu run (`20261204T094852Z-3104719`) yielded black
  captures before reaching a Fun session. Wine logged Direct3D initialization,
  then the 25-second timeout and X11 cleanup reported `BadPixmap`. This does
  not isolate the earlier in-race black-capture cause. A later run captured the
  bounded Plasma trajectory described above.
- The runner's isolation-only smoke passed again in
  `20261204T140335Z-3216541`, verifying the canonical executable, DAT and
  launcher hashes on the read-only mount. This was not a game launch and adds
  no Missile runtime evidence. The standard differential presets cover vehicle
  driving, not Fun weapon input. The later original Missile trace is recorded
  below; its impact and complete trajectory remain open.
- A follow-up probe (`20261204T145552Z-3256611`) configured `FUN_TRACE=1` and
  the front-slot firing input for Deathmatch, but stopped before launching the
  game: the isolated Xvfb smoke and hash checks passed, then `wineboot -u`
  timed out at 120 seconds during the dedicated prefix update. No QA traces
  were written, and the pre-run profile hash was restored. This runner setup
  failure provides no original Missile evidence; see
  `analysis/evidence/FUN-MISSILE-ACCELERATION.md`.
- The subsequent isolated run (`20261204T155237Z-3334038`) completed the
  world-41 menu route, purchased ID 3 and captured its original projectile
  trace with no state preparation. The first seven samples match the corrected
  native trajectory test. The trace shows active count 1 through tick 569 and
  0 at 570, but this run did not identify why. The canonical media hashes
  passed before and after; the retained raw trace remains under ignored
  `analysis/raw/runtime-traces/`.
- The edge-hook follow-up (`20261204T184019Z-3383916`) records slot 0's signed
  lifetime changing from 32701 to -1 after `FUN_00412ad0` at tick 570; active
  count becomes zero on that tick. It also captures post-call XYZ. Pinned x86
  shows the non-reflecting path rewinds XYZ to the segment-edge intersection,
  supporting that interpretation of the hook output. Native canonical-world
  replay matches the tick and XY, and now matches Z through tick 569; exact
  contact state, face identity, natural or opponent impact and broader attribution remain
  open. Its route wrapper rejected the redundant first intro click because no
  window was under the pointer, while subsequent clicks and the race trace
  succeeded. See `analysis/evidence/FUN-MISSILE-ACCELERATION.md`.
- Score-limited solo results flow through the results table and overall rating
  before returning to the Fun selector. A natural one-minute CTF run also
  reaches the original one-player Results panel with rank 1 and 0 points.
  A prepared timed-expiry original run and a native one-minute CTF smoke also
  follow results → rating → Fun selector with zero points. Multi-participant
  ties, natural-timeout confirmation clicks and Fun
  pause/quit return beyond the sampled Deathmatch and prepared-possession Keep routes remain open.
- The Fun HUD uses original solo first-place, points, minimap and health resources and displays
  the Ammo Up/Armor Up banners. Multiplayer rank and other indicators remain incomplete.

## Delivery scope

This MCR-12 continuation includes weapon, ammunition and pickup behavior needed
for faithful Fun Mode gameplay. The earlier blanket exclusion of weapon
mechanics no longer applies. Native ID 2 Plasma uses its captured straight-shot
definition and edge-reflection path. One original world-41 shot matches four
native launch and direction-change samples; edge identity remains open. Native ID 3 Missile uses its captured straight launch and
acceleration path; its first seven world-41 original trajectory samples now
match, and one tick-570 expiry inside the original edge handler is observed.
The post-call XYZ is captured; native replay matches its edge tick and XY and matches Z through tick 569;
exact contact state remains open. Exact face identity, natural or opponent impacts, broader damage attribution and other tracks
remain open. ID 8 Disruptor has a bounded static/native implementation of its
captured definition and pass-through hit behavior. One original stationary
launch matches both native slots through tick 510; one prepared original self-impact matches native health, source, masks and persistence. Natural and opponent impacts remain unverified. Existing Laser and machine-gun experiments are bounded;
other weapon IDs and Ammo Up/reload remain open.

An isolated original world-41 run bought and fired a level-one Laser, then
used a prepared definition-10 contact to restore its consumed count from 0 to
1 and display Ammo Up. Ghidra 12.2 headless analysis of the hash-pinned
executable confirms that interaction kind 22 calls the reload routine
`FUN_0040ed20`. The native smoke now buys and fires the Laser, then prepares
only the pickup contact; it verifies 0-to-1 restoration, sound event 419 and
the banner. Repair contact is tested separately with sound event 420. Sound
event requests are verified; acoustic equivalence is not measured.

The combined Missile and Ammo Up fixture also fires the purchased ID 3 before
the prepared pickup contact, then checks its one-round slot returns from empty
to capacity and requests event 419. That covers native integration only; the
original Missile pickup path remains unobserved.

## Deathmatch combat limitations

- Normal offline Deathmatch creates one human
  participant. Original two-participant captures cover only the bounded kill and
  respawn cases recorded above; the rest of the two-participant rules is tested
  with controlled fixtures.
- Standings (`FunModeSession::standings()`) rank by score and carry eliminations,
  self-destructions and a positional rank. Equal-score order and shared rank
  are inferred, not verified against the original.
- The deterministic two-participant test (`tests/fun/fun_mode_session_test.cpp`)
  drives kills, self-destruction with the penalty floor, 120-update respawn,
  the score limit and the 600-update runout through the session rules. Its hits
  are direct fixtures, not projectile physics.
- QA-only, NOT ORIGINAL: `MCR_QA_FUN_CONTROLLED_PARTICIPANT=<1..7>` (unset or 0
  is normal solo play) adds stationary extra participants
  (`include/mcr/simulation/fun_qa_stationary_participants.hpp`). They never move,
  fire or steer. Owner projectiles hit them, and they go through the same
  attribution, destruction, respawn, score, limit and standings code as the
  owner. Placement (2.0 m ahead of the owner, plus 1.5 m per extra target), the
  exclusion of destroyed targets from hit candidates, and the flag-world vehicle
  list are fixture choices. Whether original projectiles skip inactive victims is
  unverified. The owner remains the only shooter, so hits report attacker 0.
  Verified: `fun-qa-stationary-participant` (headless; Laser and Missile duels
  with credited kill, 120-update respawn, score-limit finish and standings).
  Native drive loop, Deathmatch (`mcr-fun-frontend-smoke.py --mode deathmatch
  --laser-fixture --controlled-participants 1`): with `MCR_QA_FUN_CONTROLLED_ROUNDS=2`
  the owner's Laser pulls at ticks 400 and 480 destroy participant 1, which is
  credited (`owner_score=1`), respawns exactly 120 updates later, and the
  one-minute finish (last pose tick 8160 = 7560 + 600-update runout) shows two
  ranked rows (`Alpha` 1, `Participant 2` 0) in `deathmatch-results.png`. The
  cancel path also shows both rows (one track). The finish path passed on two
  relaunched tracks.
  Only Deathmatch has this kill check; multi-participant HUD and ties remain open.
- Deferred: AI or networked opponents, finish and lap guards beyond
  `finish_lock`, natural pre-green destruction, other damage sources and
  environmental protection, full fidelity of IDs 0-8 beyond the bounded
  captures, EMP/oil/glue/cluster side effects on opponents, and multi-participant
  HUD presentation.

## Validation

- On 2026-12-07, after the hosted-combat change, the dev and core presets
  configured, built and passed headless CTest with `DISPLAY` and
  `WAYLAND_DISPLAY` unset and the four Xvfb-backed tests excluded. Dev: 93
  tests, 92 passed, 1 skipped (`native-race-projection-local-capture`, asset-gated).
  Core: 100% passed out of 90 counted tests; `msd-local-asset` is disabled in
  that preset. `check_docs.py` passes. `mcr_preservation_audit.py` was
  regenerated (it now indexes the parity matrix in `reconciliation.json`) and
  `--check` passes. No GUI or Wine run was made in this pass.
- Python unit tests were not re-run in this pass. The last recorded run was
  208 tests with two skips.
- The targeted native Plasma smoke bought and fired ID 2 on world 41. The full
  33-session frontend matrix passed at commit `086e12e`: Deathmatch, Capture
  and Keep on DAT worlds 41-51. The later Disruptor change adds instrumentation and a prepared impact regression;
  the full matrix was not repeated for that change. This is native regression coverage, not
  original-runtime parity.
- The targeted native Missile fixture buys ID 3 through the Capture garage on
  world 41 and checks that tick 400 consumes its round and creates one
  projectile. `fun-mode-session` now compares seven native speed, lifetime,
  direction and position samples with the original world-41 trace at ticks
  504–510, in addition to the speed-cap regression and a synthetic
  non-reflecting edge-expiry case. The original tick-570 edge-handler expiry is
  observed with post-call XYZ `(5.482646465, -0.225300953, 0.0299999993)`.
  The canonical world-41 asset replay matches edge tick and XY and Z through
  tick 569; exact contact state, face identity, natural or opponent impacts and
  Ammo Up pickup remain unverified.
- The Missile fixture now composes with the Ammo Up fixture: after firing at
  tick 400, a prepared tick-499 contact restores the one-round slot from zero
  to capacity and records sound event 419. This extends native purchase/fire/
  refill integration; it does not establish natural collection or original
  Missile pickup parity.
- The targeted native Disruptor fixture buys display cell 4 (ID 8) through the
  Capture garage, then verifies that one consumed round creates two projectiles.
  `fun_mode_session` checks ID-8 acceleration, two explicit prepared target
  hits across updates, persistence after impact and the participant hit mask.
  A separate original stationary launch matches both projectile slots at ticks
  504–510; a prepared original self-impact matches native aggregate health, source,
  masks and persistence. Opponent and natural impacts remain unverified.
- Storage cleanup removed only regenerable outputs in `build/dev` and
  `build/core` (about 320 MiB total); `df` reported 21 GB free on 2026-12-06 after lossless compression of Wine logs. Original captures remain ignored locally.
- Remote CI is skipped for Draft PRs, so local builds, tests and isolated
  comparisons remain the primary validation; PR #22 is ready for review and
  its CI covers the asset-free tests only (asset-gated tests report Skipped).

Reproduce with canonical local assets:

```sh
cmake --preset dev
cmake --build --preset dev
TMPDIR=/var/tmp ctest --preset dev --output-on-failure

cmake --preset core
cmake --build --preset core
TMPDIR=/var/tmp ctest --preset core --output-on-failure

TMPDIR=/var/tmp python3 -m unittest discover -s tests -p 'test_*.py'
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_preservation_audit.py --check
git diff --check

LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode all
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --ammo-pickup-fixture --track-count 1
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --plasma-fixture --track-count 1
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --missile-fixture --track-count 1
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode deathmatch --laser-fixture --controlled-participants 1 --finish-fixture --track-count 2
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode keep --objective-fixture --timed-finish-fixture --track-count 2
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode keep --countdown-escape-fixture --track-count 2
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --disruptor-fixture --track-count 1
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --missile-fixture --ammo-pickup-fixture --track-count 1
```

## Original comparison boundary

The highest-confidence Fun gameplay observations are hash-pinned world-41 runs
and a bounded world-42 seed-to-first-flag trace in
`analysis/evidence/FUN-MODE-RULE-STATIC.md`,
`analysis/evidence/MCR-12-FUN-CANDIDATE-LIST.md`,
`analysis/evidence/MCR-12-FUN-TIME-LIMIT.md`,
`analysis/evidence/MCR-12-FUN-NATURAL-PICKUP.md` and
`analysis/evidence/MCR-12-FUN-NATURAL-KEEP.md`, and
`analysis/evidence/MCR-12-FUN-KEEP-CARRIER-LOSS.md`. The Ammo Up run restores one
consumed slot; a prepared two-pilot hit establishes one credited Deathmatch
event. Natural CTF and Keep runs used target-guided controllers and do not
prove full vehicle parity, general objective placement or all-world behavior.

Open comparisons include uninterrupted natural Keep awards beyond the
thirteenth observed point (one additional award from a prepared score-14
baseline is recorded), other carrier-loss causes and respawn positions, expanded objective
placement and RNG behavior on other tracks/modes and later placements (the
world-42 startup stream is matched through its first flag draw), broader Deathmatch
attribution guards, multi-participant timer ties and ranking, natural-timeout
confirmation clicks, the exact runout-to-zero update, unsampled Fun pause/quit cases and frontend cleanup,
and full HUD status. The one-world RNG match does not establish random
behavior on the other tracks. Weapon behavior remains incomplete and is part of
MCR-12 acceptance: Laser and machine-gun damage/attribution need broader original
comparison. One original Plasma shot and its tick-560 direction change now
match four native world-41 samples; edge identity and broader parity remain open.
Missile launch and the first seven world-41 trajectory samples now have a
bounded original/native comparison, and the original tick-570 expiry is traced
to `FUN_00412ad0`. Its post-call XYZ is captured; pinned x86 supports reading it
as the edge contact, and native replay matches tick and XY plus Z through tick 569. Face
identity, natural or opponent impact and Ammo Up behavior remain open. Native combat
path for ID 1 uses statically recovered steering and has one prepared solo launch comparison; ID 5 has one prepared stationary launch comparison and ID 7 has one prepared launch/reflection comparison. ID 6 has a bounded static/native path;
its original self-hit is observed with prepared position; other impacts remain unverified. ID 8 has one matched original stationary launch and one prepared self-impact; other launch states and natural or opponent impacts still need original comparisons.

## Storage and preservation

The canonical executable, DAT, extracted resources and original captures stay
local under ignored paths. No proprietary executable, raw asset or private
profile is committed. The REA projectile evidence bundles
(`analysis/raw/rea/mcr12-fun-plasma-evidence.json`, 2.8 MiB, and
`analysis/raw/rea/mcr12-missile-evidence.json`, 3.3 MiB) and captured weapon
definition table remain ignored; the REA binary session was closed after
export. At the latest check (2026-12-04), after local builds and tests, the
root volume had about 12 GB free (95% used). The 15 run directories from the
11-world capture campaign, including retries and incomplete attempts, use
about 260.5 MiB allocated. The world-42
RNG run adds about 16 MiB of runtime logs and 2.1 MiB of QA files; the compact
candidate records themselves are only a few kilobytes each. Keep future runs
bounded and avoid duplicate raw recordings.

## Canonical reference

Asphalt Duell only, hash-pinned:

- AsphaltDuell.exe SHA-256: 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af
- datfile.dat SHA-256: 0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4

eGames Mini Car Racing remains out of scope
([ADR-0001](decisions/0001-ASPHALT-DUELL-REFERENCE.md)).

## Historical snapshot: interrupted MCR-10 goal (2026-11-18, commit `b66fafe`)

**This is a dated historical record. MCR-10 was subsequently completed and
merged as PR #13; the open items below were carried into the MCR-11 audit as
future work.** Branch `mcr-10a-dynamics-foundation`, 73 commits ahead of
`main`, clean tree. Work was
done in two stages: an earlier Gemini session (start grid, QA integration, countdown/false
start/respawn, barrier damage) and a Claude `/goal` run ("continue from where gemini
stopped") that ended at the 5-hour limit at 12:38 UTC. Last verified locally: dev 47/47,
core 43/43 tests. Per-outcome detail: [Time Trial report](MCR-10-TIME-TRIAL-REPORT.md).

This section is a **dated snapshot at `b66fafe`**. Several items it lists as
open were closed after it was written (course-4 ramp/jump, drift smoke,
airborne body/shadow, drift lean, volcanic off-road). MCR-10 was then merged as
PR #13. Read the current-state sections below and
[MCR-10-HISTORY.md](MCR-10-HISTORY.md) for the later status; do not quote this
snapshot as current without checking the commit.

**GOAL.md section 14 vs. state** (V = verified against original captures):

| Section 14 outcome | State |
| --- | --- |
| Countdown and lights; valid/false start | V logic and timing (course 0, row 2; all 35 courses reproduce the false start); lamp sprites from DAT 357 |
| Destruction and damage | Damage, respawn timer and pose V; explosion visual is a frame-fitted 2D overlay, original renderer code **not located** |
| Speed/accel/traction/armor dataflow | V at Time Trial upgrade levels (engine +2, tires +2, armor +0); other levels formula-only, unreachable in this mode |
| Off-road slowdown | V on class 1 (courses 8, 23); face flag 2 shows no effect on course 0; theme-9 volcanic off-road effect (health -2, lava hop, velocity-derived steering kick) **Verified** on course 27 (`MCR-10-VOLCANIC-SURFACE.md`); snow/water themes unmeasured |
| Green/red boosters | V (courses 20, 23) |
| Oil, glue, type-2 and type-5 hazards | Effects V per record type; in-game names inferred from sprite appearance, not read from the binary; glue on one record only |
| Ramp, jump, landing | **Verified** (course-4 ramp + booster jump, 2026-11-18; course-24 hop raw pose and course-10 bridge remain regression-verified): takeoff tick 735, 151-tick flight (peak z 0.8796), landing tick 887 and 510 post-touchdown ticks match an official `compare` on course 4 / model 2 / variant 8 with explicit `pos_z`/`vel_z` channels and an exact booster push counter (peaks: raw pos 6.2e-5, pos_z 2.4e-5, vel_z 7.4e-5, yaw 1.3e-5). Root cause fixed from x86: the neutral-steering yaw snap (`0x408982..0x408a50`) is gated only on steer_target `+0x8a8` == 0 and steer_smoothed `+0x894` == 0 (no airborne/speed check; the target latches every 6-tick call while the smoothed value updates only when grounded — `FUN_0040d2b0`), so the original keeps snapping the airborne yaw after touchdown; the native's extra `airborne_flag` gate froze it one step in. The same fix also resolved the bridge round trip's former tick-5639 divergence (now MATCH over all 6450 ticks). The booster push z-component (`+0xa50`) is dead storage — takeoff vertical velocity comes from the ramp slope clamp. Residual (separate item): the course-24 signed-speed reverse-phase drift from tick 223 is a different root cause and stays open |
| No layer teleport at crossings | V (course 10 bridge round trip, 6450 ticks): under the deck twice at Z 0 (error 1e-5), ON the layer-1 deck twice at Z 0.5 with matching layer windows, one ramp ascent Z 0→1.0 (error 1.1e-4); after the course-4 yaw-snap fix the raw pose and kinematics MATCH the original over the full 6450 ticks (peak raw pos 1.1e-4 at tick 1992; the former tick-5639 second-east-U-turn divergence is gone). The earlier 240-tick underpass case is course 10 (the "course 11" label was wrong) |
| Collisions | V for barriers (courses 0, 24); the barrier candidate list is now the original four-anchor AABB. Trackside obstacles, high-speed and height-aware cases not covered |
| Drifting wheel effect / light smoke / off-road dust | **Verified** on `c3_drift_lean` (kind 1) and `c8_offroad_dust` (kind 2) for emission, body drift roll (`FUN_0040b9c0` + Branch B signed `lat_accel`), `0x45c61c` wheel-anchor/skid recenter scale (`1/256`), 72-tick off-road dust cooldown (`FUN_0040b460`), `FUN_004399a0..FUN_0043aa10` ribbon compositor with SHA-256-verified `.data 0x46484c` noise table, and `FUN_00423c50` pre-body pass order (`c3` MAE `0.675 -> 0.245`, `c8` MAE `0.773 -> 0.155`); bounded residuals remain on ribbon edge noise, skid private-LCG fade, wheel spokes, and unverified theme-1/9 dust kinds 4/5 (`MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md`) |
| Minimap | Outline decoded and drawn, car marker approximated from a fitted transform; not pixel-compared |
| Timer and completion | Format, lap/finish, lock and post-finish braking V on a 3468-tick one-lap capture (official `compare` MATCH); lap total read as 1 on course 0 only |
| HUD | Digits (resources 198-217) and `BZ:` label (252) decoded from the DAT; `LAP` label, colons, status bar, event banners still placeholders or absent |
| Differential QA | Delivered (scenarios, `finish_lock` replay event) |

**Where it stopped.** The last 15 turns (about 12:07-12:38 UTC) were a HUD/explosion sprite
hunt: font resources, widget path, DAT image survey, digit decoding, banner resources
233-252, then the banner-to-event slot hypothesis (`FUN_0040eb50`, resource 250 for
`Fehlstart!`). The hypothesis is **unverified**: no original frame shows a banner.

**Was it looping?** Partly. The gameplay mechanics were not looped on; they closed with
captures. The `/goal` stop condition ("section 14 satisfied") could never turn true because
visual items remained, so every pause ended with "section 14 is still not satisfied" and
re-triggered work. The agent also said several times it would stop rather than start an
open-ended search, then did so one commit later. Two earlier diagnoses were wrong and later
corrected (late-lap drift "chaos"; `FUN_0040c840`/`FUN_0040d380` as explosion code). Items
that are hard blocked rather than looping: the explosion renderer, the `LAP` label and
colon sprites, and any banner-order check, all need original frames taken with the HUD
visible (the QA frames are pre-HUD) or REA tracing of the render path.

**Still open, by priority**
1. GOAL.md section 7 acceptance: cases 1, 2, 3, 6 remain **Verified** on the course-10 bridge round trip; cases 4/5 (takeoff/airborne/landing) are now **Verified** on the course-4 ramp + booster jump (official `compare` MATCH over the full flight and 510 post-touchdown ticks). Remaining in this area: the course-24 signed-speed reverse-phase drift from tick 223 (separate root cause from the course-4 yaw snap; documented in the [course-4 jump evidence](../analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md)) and the second model/variant generalization of the course-4 jump (unverified, no original capture).
2. Wheel-region & off-road dust completeness (lower priority): kind-1 drift smoke and kind-2 off-road dust (`FUN_0043a7d0`/`FUN_0043a090`/`0x46484c` + `FUN_00423c50` pre-body pass order) and `FUN_0040b9c0` body drift roll are now implemented and frame-verified (`c3_drift_lean`, `c8_offroad_dust`; [evidence](../analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md)). Remaining open items: theme-1/9 dust kinds 4/5 captures, the unlocated writer for `FUN_00413220` bit `0x10` rise flag, and the private-LCG skid fade phase vs shared game RNG.
3. Collision coverage: obstacles, high speed, jump landing, elevated structures.
4. Cross-course/model verification of the Time Trial session (lap total, courses/rows beyond those captured); glue on a second record.
5. Visuals: explosion renderer, `LAP`/colon sprites, status bar, banner mapping (needs a HUD-visible original capture), minimap marker compare, and the bounded airborne shadow-edge residual at mid-flight negative pitch (D-10; original quad up to ~14 px taller, cause suspected in the separate shadow-mesh bounds path, unverified).
6. Unmodelled mine/control-malfunction status (kinds 0-2; unreachable from course records, spawn sources untraced).
7. ~~Deliverables not yet produced: visual before/after comparisons, per-attribute runtime-consumer account, manual test commands for the owner, PR/draft state check.~~ **Superseded 2026-11-20:** the PR gallery now carries before/after triptychs and start-grid pairs, manual commands are in [MCR-10-HISTORY.md](MCR-10-HISTORY.md#validation-at-the-current-head) and the MCR-10 reports, and **MCR-10 was merged as PR #13**. The remaining fidelity investigations are tracked in the MCR-11 audit, not as unfinished MCR-10 deliverables.

**Suggested next step (at `b66fafe`).** Drop the unsatisfiable stop condition. Re-scope the goal to item 1
(the stated hard blocker), then item 2, and treat the visual items as a separate
approved-capture task.

## Current state

- **MCR-13 Nitro flame (2026-12-11, branch `feat/combat-equipment-parity`):** the emitter
  `FUN_0040b9c0` is ported (`fun_nitro_flame_emitter.hpp`, x87 order). It reproduces the 40
  captured records at ticks 520 and 560 with 0 mismatches, and the DAT 357 compositor reproduces
  80 of 80 captured flame blits exactly. The native viewer draws group 1 for the local car only.
  Open: a native frame compare, the second blit group (+120,+45, second raster), the `count`
  and sprite-index writers, and a Jumpjet capture. Evidence:
  `analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md`; verify with `analysis/qa_harness/nitro_flame_verify.py`.
- **MCR-11.1 Time Trial presentation (2026-11-20, in progress, Draft PR
  `mcr-11.1-time-trial-reconstruction`):** the QA shim now captures the complete
  post-HUD 640x480 original frame at the HUD unlock `0x43d45e`
  (`frames_full/frame_full_NNNNNN.ppm`; 17 fail-closed hooks). The HUD was
  reconstructed from the frames: `LAP` DAT 218 at (9,1), big lap digits
  198..207 at (40,1), `BZ:` 252 at (480,20), small timer digits 208..217 with
  the DAT 223 colon at x 500/y 20 and 40, minimap 1:1 at (0,0) with the fitted
  marker transform, 640x20 status strip at y 460..479 and the health slot
  x 161..210/y 462..467. The sprite header was corrected to `{rows, width}`
  (198 is 25x38, 218 is 31x18); the minimap slice uses the same run-coded
  alpha; the running time is `car+0xae8 * 100 / 120`, the lap display is
  `laps_started + 1`, and the best time comes from the profile table through
  `--profile` (course `N` uses tick index `160+N`; A1 entry 160 = 4770 ticks
  -> 00:39:75). The health fill,
  status strip and lamps are decoded resources since 2026-11-30
  ([note](../analysis/evidence/FRONTEND-CAR-GRAPHICS.md#remaining-time-trial-pixels-recovered-2026-11-30)).
  `compare_mcr111_hud_frames.py` renders the native
  640x480 frame and compares it with the retained original replay: on a
  valid-start course-0 run the full-frame MAE is 0.96-1.13, the status strip
  2.82 and the alignment-control background 0.12-0.45; the health interior is
  pixel-exact at 40/80 and at destruction. Remaining gaps recorded then: minimap/marker edges, the
  hidden-vehicle arrow fill (the 57-frame sample confirms its direction; exact
  visibility branch and full-window geometry comparison remain open), the
  destruction debris renderer,
  and multi-player HUD branches. See
  [MCR-11.1 evidence](../analysis/evidence/MCR-11-1-HUD-FULL-FRAME.md).

- **MCR-11 executable inventory and preservation audit (2026-11-20, Draft PR #16):** a deterministic headless Ghidra 12.2 export inventories **1,359 recognized function records** (`AsphaltDuell.exe` SHA-256 `75df2508...`): **1,259 internal functions** and **100 external imported functions**, including 15 thunks and 464 compiler-runtime routines. Primary categories reconcile exactly: 562 `game_logic`, 57 `platform_integration`, 464 `compiler_runtime`, 100 `external_import`, 7 `import_thunk`, 0 identified `third_party_library`, and **169 unclassified** game-region candidates. The audit links **143 functions** to the 139 manually curated FUNCTION_MAP rows without flooding that map; the separate machine-readable layer records 27 prose-only addresses, 6 evidence-only addresses, 5 duplicate rows and 3 status conflicts. Independent whole-executable coverage is **156/1,359 investigated (11.5%)**, **106/1,359 implemented-any (7.8%)** and **74/1,359 verified-any (5.4%)**; the 74 verified rows split into **67 direct (bounded/runtime), 7 indirect-only, 0 strong whole-routine equivalence**, with **2 known divergences excluded**. Application coverage is **155/619 investigated (25.0%)**, **105/619 implemented-any (17.0%)**, **73/619 verified-any (11.8%)**; the separate curated race-path denominator is **61 functions across 9 stages, 35 verified (57.4%)** (32 direct, 3 indirect-only, 2 known divergences excluded). The follow-up hardening in PR #16 makes `--check` compare every committed generated artifact against a fresh recomputation, adjudicates the three conflicting FUNCTION_MAP statuses in `manual_review.json`, exposes the fidelity bands separately, and documents the three maintenance levels in `AGENTS.md`/`WORKFLOW.md`. Recognition gaps remain explicit: 70,333 of 372,736 executable bytes are outside function bodies (48,253 code bytes, 45 prologue candidates), and evidence-confirmed WndProc `0x426050` and menu handler `0x42eb50` are outside the recognized function set. See [inventory](EXECUTABLE-INVENTORY.md), [preservation audit](PRESERVATION-AUDIT.md), [race-path map](RACE-PATH-MAP.md), and [evidence](../analysis/evidence/MCR-11-EXECUTABLE-INVENTORY.md); the machine-readable data is in `analysis/inventory/`.

- **MCR-10 race lifecycle (opt-in `mcr_race_viewer --drive --time-trial [--time-trial-laps N]`):** `TimeTrialSession` (`src/simulation/time_trial_session.cpp`) reconstructs `FUN_00420fb0` countdown stages (ticks 120/240/360 to green), the start-line false-start rule (a probe crossing a kind-2 checkpoint segment while stage <= 2 applies 1,000,000 damage via `FUN_0040ef00`; the respawn timer stays pinned at 120 until green), `FUN_0040d380` destruction, `FUN_0040ab00` respawn on the last crossed segment, lap counting and the post-finish control lock. Observed: destruction is triggered by crossing the line, not by throttle alone; control zeroing during the countdown is only for `[+0x16d8]==2`. All 35 courses reproduce the false start under full throttle; course 0 / model row 2 matches an original capture (crossing at sim tick 35, health `-999920`, physics frozen from tick 37). The green (type 3) and red (type 4) arrow boosters match 600-tick course-20 and 330-tick course-23 captures (push along the record direction, `FUN_00408470`/`FUN_0040e480`), the type-5 spin hazard three course-32 captures (negative, positive and zero steering at contact), and hazard types 0 and 2 course 23/24 captures; the red booster (type 4) matches a 330-tick course-23 capture; type 1 (glue, an unscaled `2 v^5` drag) matches a 624-tick course-23 capture, and a planner-routed one-lap capture confirmed the finish lock and the post-finish braking term. The post-green respawn (tick 478, gantry pose) and stage schedule also match a 720-tick original capture. **UNVERIFIED:** other courses/models against the original, the Time Trial lap count, spatial-grid candidate ordering, explosion/lamp/HUD rendering and dead-car physics. The session is rejected with replay record/playback. See [race lifecycle evidence](../analysis/evidence/MCR-10-RACE-LIFECYCLE.md). Barrier collision is verified against an original capture (course 0, model row 2, `wall_hit` scenario): damage formula, model-derived collision ellipse (`FUN_00408110` `+0x7e0/+0x7e4`) and removal of a non-original wall-drag term bring a 360-tick wall run to 5e-6 agreement; other models/courses are unverified. Remaining work is tracked in the historical snapshot above and the MCR-11 audit.

- **MCR-10 barrier collision & scenery occlusion fidelity:**
  - Barrier collision in `CourseCollisionWorld::resolve_barrier_collision` (`src/simulation/original_physics.cpp`) now reconstructs canonical `FUN_00409650`: transforms the vehicle into an oriented bounding ellipse (1.5 longitudinal aspect stretch along forward heading `(fy, fx)`), evaluates candidate barrier edges (`neighbor < 0`), accumulates inward unit normal vectors, restores world-space normal, performs composite penetration correction, evaluates speed-dependent restitution `0.99 + 0.5 * clamp(vn / speed, -1.0, 0.0)`, damps tangential velocity, and resets grip state to drift (`+0x8b4 = 0`, `+0x8b0 = 1`).
  - Vehicle scenery occlusion in `native_race_viewer.cpp` decodes the visibility grid across all 35 Liga courses (removing the A1-only restriction). Viewport bounds passed to `build_native_visibility_runs` are converted to 640-pixel screen coordinates (`{bounds.x_origin, bounds.y_origin, bounds.x_origin + bounds.width / 2, bounds.y_origin + bounds.height}`, matching `course.camera[0]`), restoring scenery and bridge occlusion runs.
  - Layer codes from `FUN_004137a0` and `FUN_00413a10` are ported: vehicle visibility uses `surface_material == 0 ? 0x6 : 0x4` and ground shadow uses `surface_material == 0 ? 0x7 : 0x5`.
  - Ground shadows across all 35 courses and 8 vehicle models now use the x86-reconstructed `project_native_race_ground_shadow` pipeline (`src/render/native_projection.cpp`, `src/app/native_race_viewer.cpp`) matching `FUN_004176d0` (`+0x2bc`), `FUN_00417830`, `FUN_00416f50` (`+0x11c`), `FUN_004138d0`, and `FUN_00413a60(mode=0)`, removing the canonical A1 hardcode and bounds-centered fallback. On canonical A1 it preserves exact vertices, `{286,214,374,242}` bounds, and the 539-pixel FNV-1a mask (`0x74a67a716043d250`); all 8 models (`0..7`) project valid in-viewport shadows, and `compare_mcr10_body_captures.py` passes `15/15` (`0x424278` captures, `bounds=eq`, `dy=[0,0]`, `max_abs_dx <= 0.013px`). **Airborne parity is now frame-verified** on the dense course-4 jump capture (2026-11-19): the original's body path consumes no height-above-ground state (the inferred `*119.0` anchor shift was removed; body centroid error 0 px at every sampled airborne tick), and the shadow's only height term is the instruction-verified `v118 = trunc((-voff*0.1 - h)*2560 + 0.5)` sun displacement applied equally to x and y (`2560*v118`; renderer scalars `[+0x10c]=2560`, `[+0x110]=0`, `[+0x114]=2560` from `FUN_00413450`); the apex frame diff dropped 5248 -> 55 px (84.8% over all 140 frames, tick 1040 frame-identical), with a focused height-step regression test in `tests/render/native_race_projection_asset_test.cpp`. Bounded residual (D-10 in `DEVIATIONS.md`): at mid-flight negative-pitch ticks the original's shadow quad is up to ~14 px taller than the native's (offset up to (19,10) px at tick 1090), apex and touchdown match; suspected shadow-mesh bounds difference under pitch, unverified. Remaining limits: static `(0, +pi/4)` sun configuration on a local flat ground plane; sloped terrain and frame-locked turning motion remain unverified against runtime captures. `native_renderer.cpp` scanline coordinates operate in 1280-pixel intermediate space aligning with `run.right_x * 2`. See [course-4 airborne render evidence](../analysis/evidence/MCR-10-COURSE-4-AIRBORNE-RENDER.md).
  - Subtle drifting wheel effect reconstructed from `FUN_0040bb80` (`0x40bba3`) and `0x423fe5`: visual steering angle is quantized to 8-bit angular units divided by `1.3 * pi`, then reconstructed with `2*pi/256`, producing the canonical `2.0 / 1.3 = 1.538x` front-wheel steer amplification during cornering and drift.
  - Model-derived wheelbase recovered from `FUN_00408590` at VA `0x408b39` (`field_7d0 - field_7cc`): populated from DAT mesh contact anchors (`OriginalVehicleContactAnchors::wheelbase`) and used by bicycle-model yaw integration. Together with Quick Race default upgrade levels `(0, 0)`, this achieves 100% grip agreement (0 slide samples) and reduces heading RMSE to `0.0386` rad on `flash2_row0_left_turn`.

- **MCR-10 drift inclination & wheel-region effects (2026-11-19, Verified on `c3_drift_lean` & `c8_offroad_dust`):** Aligned physics `pitch`/`roll` (`orig[t]` vs `native[t+1]`) already matches across all 1,134 `c3` ticks to `<= 5.18e-7 rad` (the raw CSV lag was an index-convention offset). Three x86 rendering/anchor fixes resolved the frame diffs: (1) `original_model_contact_anchors` now uses `.rdata 0x45c61c = 0.00390625f` (`1/256`, fixing a 4–7 px longitudinal wheel-anchor and skid-mark shift), (2) Branch B (`FUN_00408590` `0x4092ef..0x4092f9`) preserves signed `lat_accel` for `FUN_0040b9c0` additive body-only `drift_lean = clamp(lat_accel / -300.0f, -0.3f, 0.3f)` (zeroed while spinning, excluded from ground shadow), and (3) `OriginalSmokePool` + `FUN_0040b460` 72-tick off-road dust cooldown (`{2,4,2,2,2,2,2,2,2,5}`), the SHA-256-verified `.data 0x46484c` 8,192-byte noise loader (`D-04`), and the `FUN_004399a0..FUN_0043aa10` ribbon compositor run in `FUN_00423c50` order (`0x423cbb` skids -> `0x423dbc` shadows -> `0x424093` smoke/dust -> `0x42410a` vehicle bodies), eliminating windshield/hood overdraw. Results: `c3_drift_lean` mean MAE `0.6750 -> 0.2454` (car-box `>24` px down `84%–92%`, dark-body IoU `0.553 -> 0.887`), `c8_offroad_dust` mean MAE `0.7733 -> 0.1550` (`>24` px down `88%–97%`, IoU `0.538 -> 0.961`), and `26/26` matching retained captures remain MATCH (`bridge-c10` 6,450 ticks, `c4-shadow-bounce-dense` 140 frames with mean MAE `0.1972 -> 0.1592`). Bounded residuals: ribbon edge rounding/dither, private-LCG skid fade phase, wheel-spoke spin phase, and uncaptured themes 1/9 dust kinds 4/5. See [drift lean and wheel effects evidence](../analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md).

- **MCR-10 volcanic off-road and course-21 occlusion (2026-11-20, Verified):** Course 27
  (theme 9) now reproduces `FUN_00408590` `0x408883..0x40897c`: while off-road
  (`+0x7c8 != 0`) on a theme-9 course, a velocity-derived byte
  `u = int32((vel_x + vel_y) * 65536) & 0xff` arms a 9-47 tick timer (decremented in the trigger tick), subtracts
  2 health (`FUN_0040ef00`), applies the `FUN_0040d190` lava vertical velocity
  (`dot(forward, planar_vel) * sin(pitch) + ((u+0x100)*0.88/800)*speed/3`), and
  accumulates `(u-0x80)/2000` into smoothed steering every tick. The official
  course-27 compare now MATCHes all 1,184 ticks (peak raw pose `6.9e-6`, speed
  `5.1e-6`, yaw `9.9e-6`, `pos_z` `5.5e-9`, `vel_z` `4.3e-7`; former tick-637
  yaw divergence gone). The original does switch `surface_index` to 1 on the
  volcanic face; the GOAL's `surface_layer` comparison mixed the separate
  `+0x7b8` layer field with `+0x7c8`. Course-21's partial-body disappearance is
  **original behavior**: aligned original/native frames match yellow-body
  counts to 0-2 px (MAE ~0.11) while the car is progressively clipped by the
  moving course visibility-layer boundary (qualitatively a raised track crest;
  exact face/mesh unverified) from ticks 3214-3244, then reappears at 3245. The former "dense collapse"
  was a `--drive-capture-at` batch-capture artifact (placeholder batch-end
  frames); the harness trimmed-replay path is authoritative. See
  [volcanic evidence](../analysis/evidence/MCR-10-VOLCANIC-SURFACE.md),
  [course-21 evidence](../analysis/evidence/MCR-10-C21-DISAPPEARANCE.md), and the
  [goal report](MCR-10-VOLCANIC-AND-C21-REPORT.md).

- **CI infrastructure (2026-11-20):** automatic [ci.yml](../.github/workflows/ci.yml)
  now targets the repository-scoped `[self-hosted, Linux, X64, m910q]` runner
  inside a digest-pinned Ubuntu 26.04 job container. SDL3 3.4.2, Mesa/GLX,
  Xvfb, Python/Pillow, CMake and Ninja are pinned, and a persistent ccache
  volume capped at 2 GB accelerates repeat builds. The `dev` and `core`
  configure, build, CTest and headless `glxinfo` gates are unchanged. Checkout
  is a shell `git fetch` of the exact event ref: the first ready run
  (2026-11-20) failed at `actions/checkout` because the DinD job container's
  read-only `/__e` mount had no Node 24 runtime; its replacement then needed a
  Git `safe.directory` entry for the runner-owned mount. The following
  self-hosted run passed in 3m 32s: `dev` 47 tests (0 failed, 8 existing
  asset/QA skips), `core` 43 tests (0 failed, 7 existing skips), and the
  headless OpenGL check. Ccache was cold at 146/146 misses. Draft PRs and
  external fork PRs skip the self-hosted job; the protected
  `mcr06-protected-assets.yml` workflow remains independent. See [CI.md](CI.md).

- **MCR-10 native driving path:** `mcr_race_viewer --drive` advances one `OriginalVehicleState`; reset, sampled input, telemetry, v1 replay checkpoints, scene updates and rendering use that state. Original/native driving parity remains unresolved beyond verified differential captures. The Time Trial player-slot rule now follows the selector-3 descriptor-1 branch across the 35-course asset matrix; exact original post-seed pose, ground/contact, and camera parity remain open. Static x86 tracing recovers the patterned, clipped skid line, 5,000-record pool, randomized per-record lifetime, `0x2104` RGB565 color, and 1,200-tick fade. The viewer now ingests emitted lines after each fixed step and composites individual 2×2 records with that lifetime/fade behavior; focused native tests pass. Static contact tracing and the active native drive path now derive four model-specific anchors from DAT bounds/header fields (using `.rdata 0x45c61c = 1/256`), apply `Rz(yaw)*Ry(-pitch)*Rx(roll)`, the `0.7` scale, and origin translation. `FUN_004083f0` uses their XY bounds for ground candidates; `FUN_0040b460` consumes them for skid/smoke/dust endpoints; `FUN_0040a0a0` still samples terrain at driver center. The barrier broadphase remains center-radius based. Native pitch/roll evolution matches original driver fields `+0x780/+0x788` to `5.2e-7 rad` on `c3_drift_lean`; slope-azimuth mapping on general banked geometry remains broader than one course. Focused tests cover fixture geometry, active-step use, replay playback with environment-supplied geometry, and all 104 model resources. The native C2 center-contact invariants pass on all 600 steps. Four per-wheel ground heights remain unverified. Static skid tracing establishes zero initial phase (`+0xb31..+0xb34`), strict-bound phase gating, and visual skid alignment on `c3`/`c8` (`1/256` recenter fix), while the private renderer LCG remains a shared-stream discrepancy vs original fade phase (`c3` single-pixel dither deltas). Fresh native-only A1 countersteer images were recaptured from the current viewer code at exact ticks 30 and 240 (an additional tick-280 request arrived at actual tick 300, after the first collision at 289, so it was excluded). Telemetry records first skid emission at tick 214 and 108 accumulated segments at 240. The diagnostic trace is tracked at `analysis/evidence/MCR-10-PR-COUNTERSTEER.mcrtrace`. The canonical A1 stationary shadow mask (`0x74a67a716043d250`) and 44 start-grid pairs (8 models, 35 courses, 7 directions; `97.3%–100.0%` exact, mean `99.7%` in `MCR-10-START-GRID-COMPARISON.md`) match visually at start; frame-locked turning, airborne, and sloped shadows are partly verified (see `c4-shadow-bounce-dense` above and `D-10`). See the [MCR-10 QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md), [vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md), [course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md), [runtime comparison](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md), [drift lean and wheel effects](../analysis/evidence/MCR-10-DRIFT-LEAN-AND-WHEEL-EFFECTS.md), and [start-grid comparison](../analysis/evidence/MCR-10-START-GRID-COMPARISON.md).

- **Start-grid first-update limit:** Static mode-1/5/6 setup and activation fields remain relevant to that separate branch. The authorized selector-3 C2 trace captured descriptor 1, but stopped before post-correction and first-update snapshots; the retained tick-5 state therefore does not establish original ground-contact or movement-at-start behavior. See the [start-grid evidence](../analysis/evidence/MCR-10-START-GRID-QA.md).

- The final MCR-09 shadow follow-up on Draft PR #12 derives an estimated
  ground-plane axle from the captured source quad and DAT axle, retaining the
  stationary quad while preventing its height/view displacement from rotating
  around the wheel-height anchor. Static x86 establishes source XY bounds and
  projection/placement, including the `+0x118` correction arithmetic from
  renderer `+0x2bc` and `+0x11c`; the fields' physical mapping and moving-pose
  parity remain unresolved. The native-only before/after replay is under ignored
  `analysis/raw/mcr09-shadow-followup/`; its first requested tick 0 was
  captured at tick 30. An unmatched owner-supplied original screenshot includes
  trailing dark lines whose relationship to the ground quad is unverified.
  See MCR-09 evidence; owner visual review and MCR-11 fidelity work remain.
- The owner's later side-by-side shows a broad brightness difference in a
  registered background-only region as well as the reported car appearance.
  The owner confirmed a window-hover effect, and asked specifically about
  shadow position and vehicle shading. At the inferred screenshot camera,
  no code-1 environmental shadow crosses the car rectangle. A bounded original
  A1 run captured face-light fields `(10498,10498,0)`; the drive viewer now
  uses them with the traced fixed-point per-face lighting and posed orientation.
  Code-1 course runs continue to shade body spans, and flat wheel faces now
  respond too. Moving original light fields, one source-face discrepancy, and
  the owner's visual result remain unverified. See MCR-09 evidence.

- `mcr_race_viewer` composes the decoded RGB565 course and DAT vehicle in
  one native window, with A–G course and eight-model selection. A captured A1
  zero-angle vehicle and view now drive the mode-1 projection; all 198 body
  and wheel vertices reproduce the captured transformed coordinates. Other
  selections reuse that view as a diagnostic, not an observed race pose.
  The native race renderer now uses a partial reconstruction of the traced
  face path: signed face-group markers select a matrix for the
  `FUN_00413e40` normal-dot gate, then visible faces are painter-sorted by
  average projected depth. A source-marker bug found during visual review was
  corrected: body DAT faces use runtime group marker 0, while generated wheel
  faces use markers 1–4. The correction restores the body in the same driven
  20° frame where it had been culled. Cropped original and corrected native
  start/side images show two main tire discs, but body silhouette, scale,
  perspective, shading, shadow and edge detail visibly differ. The original
  side image was captured after a separate 40-second Up+Left input; no matching
  original heading or camera state was recorded. The native driven 360° circle
  leaves the A1 road and has no original comparison. At the native 45° and
  225° end-on poses, all four groups retain small owner-mask fragments even
  though the zoomed crops show no complete tire discs. This fixes one native
  body-culling bug; wheel visibility parity remains open. See
  [MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md).

- **MCR-10A physics & runtime findings:** Static x86 and isolated
  `process_vm_readv` telemetry established `+0x8b8 == 120` (`FUN_0041fc50` ->
  `FUN_00407ca0`, verified across 5,031 + 5,052 samples), the 8-model × 28-byte
  attribute table at `0x0046c8b0` (`FUN_0044edf0`) and `FUN_0044fc20` UI metric
  doubles (`include/mcr/simulation/vehicle_attributes.hpp`,
  `vehicle-attributes` test), the `FUN_004201b0` driver update order, the
  `+0x8b4` grip/slide flag (`1 = grip`, `0 = sliding`), `FUN_0040b460`
  skid-mark emission (`FUN_00424f80`/`FUN_00425010`), and Course A1 Row 2 vs
  Row 1 original-runtime telemetry (`analysis/scripts/analyze_mcr10_telemetry.py`).
  The telemetry analyzer now reports observed control-change brackets: the
  retained streams skip at least one tick in 25.5–34.1% of adjacent samples,
  and the nominal Row 2/Row 1 turn transitions differ. Their native RMSE
  launch/full-trace comparisons remain exploratory because applied six-tick
  inputs are not established. A telemetry-seeded diagnostic now finds close
  short-horizon straight-throttle position/speed agreement, but its seeded
  Up+Left window has 0% grip agreement (22/22 samples: original grip, native
  slide) and `0.2873` rad heading RMSE. Missing recovery/attitude/face state and
  asynchronous input observations leave the cause unresolved; steering and
  grip fidelity remain unverified. See [MCR-10 vehicle physics](../analysis/evidence/MCR-10-VEHICLE-PHYSICS.md),
  [MCR-10 course contact](../analysis/evidence/MCR-10-COURSE-CONTACT.md), and
  [MCR-10 runtime comparison](../analysis/evidence/MCR-10-RUNTIME-COMPARISON.md).

- **MCR-10 start-grid and camera investigation:** Static x86 shows the pinned
  dispatcher `FUN_0041ac40` (RVA `0x1ac40`, entry VA `0x41aec8`) routes selector
  3 to `FUN_00422290` (RVA `0x22290`), whose call at VA `0x4224bd` passes
  literal start descriptor 1 for driver row 0 into `FUN_0041fce0`. The
  authorized isolated C2/resource-11 run observed selector 3 at dispatcher
  entry and descriptor 1 at that seed call. Its call-side map reports
  participant 0 → driver row 0 with eligible flags. This resolves the earlier
  contradiction: `[0..7]` belongs to the distinct selector-1/5/6 path through
  `FUN_00421f10`; selectors 7–9 copy input-dependent descriptors. The route
  targeted Zeitfahren, though the menu event ID/result was not instrumented.
  The runtime record and exact limits are in the
  [start-grid evidence](../analysis/evidence/MCR-10-START-GRID-QA.md) and
  [start data](../analysis/evidence/MCR-10-START-GRID-DATA.md).

  Native `OriginalRaceMode::time_trial` now chooses slot 1 through an explicit
  mode rule, reads each course's own DAT start record, applies the model-bound
  `+0x80c` correction from `FUN_0040d440` (`position.xy -= extent *
  (cos(yaw), sin(yaw))`), and initializes orientation from the selected slot.
  Its `ground_z=slot Z`, on-ground contact, and grip startup values are native
  simulation assumptions; the original seed-time contact fields were not
  captured.
  Reset and course/model changes reuse that initializer. The asset suite checks
  35 courses × 104 models for finite corrected states, road-profile height,
  deterministic reset, and bounded camera projection. The camera transform
  remains reconstructed; original camera fields and full-frame parity are not
  established by these tests.

  **Gate status (2026-11-17):** slot selection, seed XYZ/yaw, model correction
  and camera raster origin are **PASS** against the original runtime on **all 35
  course resources** (35 of 35 from the committed script, model rows 0-7 sampled;
  max position difference 4.95e-9, yaw 4.75e-9, extents identical at 9-digit
  print precision, origins equal as integers; see the
  matrix in the start-grid data note and
  `analysis/scripts/compare_mcr10_original_matrix.py`). The selector-3 arm
  (`0x41af88` → `FUN_00422290` on the live race coordinator) seeds descriptor 1;
  the first-update pose matches native within float32 tolerance (the original
  rewrites yaw as float64). Zeitfahren = selector 3 is **PASS (observed
  chain, replicate with control id, probe-level negative)**: the Zeitfahren click at `(530,410)` leads through the
  WndProc `0x426050` message `0x466` handler and the virtual call at `0x4279cb`
  to `FUN_0042eb50`, whose store `mov [ecx],edx` at `0x42eee5` was observed
  writing 3 (old 1) to the session selector (`store_address=0x255ff8`); the
  radio index to value map is {1, 2, 3}; a replicate printed `control_id=0x438`,
  `radio_index=2` at the store (Zeitfahren by click position and screenshot; the
  names of indices 0 and 1, Neue Meisterschaft and Meisterschaft laden, follow the
  screen order and are not observed). Two no-click runs (courses 15 and 30) with the
  store probe armed never executed the store, the dialog never returned and the
  game exited. Seed-time
  ground/contact is **PASS**: for every course resource with a dumped capture (all 35 have at least one: 31
  in the original batch, four re-captured under `matrix/`) `+0x7a5 = 2`,
  `+0x8b4 = +0x8b5 = 1` and Z (`+0x7b0`) = 0 at first-update entry and exit, and
  the static audit shows `+0x7a5` has exactly four writers storing only 0
  (airborne) or 2 (grounded) and readers test zero versus nonzero, matching
  native `on_ground` and `grip_state = 1`. Remaining limits:
  image-level framing is whole-crop agreement (640x460 including HUD and car) on
  all 35 courses (96.5 to
  98.4 percent of pixels within 8 per channel; best wrong-course control at most
  19.8 percent, 8-pixel shift in four directions at most 37.1 percent), not frame-locked or
  full-image parity (the countdown lights overlay and minor 1-ramp-step
  face-shading rounding differ; 44 in-race start pairs match at 97.3%–100.0%
  exact in [start-grid comparison](../analysis/evidence/MCR-10-START-GRID-COMPARISON.md)
  and 15 `0x424278` body captures match within 0.013 px in
  `compare_mcr10_body_captures.py`); the matrix covers seed
  pose, extent, camera origin and seed-time contact, not driving or images. The start-grid P0 may
  close. See the [start-grid data](../analysis/evidence/MCR-10-START-GRID-DATA.md).

- **Full local verification (2026-11-17):** `cmake --preset dev`,
  `cmake --build --preset dev`, and `ctest --preset dev --output-on-failure`
  passed 41/41 tests; the corresponding Core commands passed
  37/37 tests (plus Python `unittest` suites, `check_docs.py`,
  `compare_mcr10_body_captures.py` 15/15, `compare_mcr10_original_matrix.py`
  35/35, and `git diff --check`). The course asset test checked 29,120 generic
  course/slot/model states and 3,640 Time Trial course/model states, camera
  projections, and resets, and `native-race-projection-local-capture` checked
  reconstructed canonical A1 ground-shadow pixel parity (539 pixels, FNV-1a
  `0x74a67a716043d250`) and all 8 models (`0..7`). See
  the [QA matrix](../analysis/evidence/MCR-10-QA-MATRIX.md) for the current
  fidelity boundary.

- The native SDL3/OpenGL vehicle viewer covers all 104 known vehicle
  resources. Vehicle fidelity boundaries are recorded in
  [COMPARISON.md](COMPARISON.md).

- **Course-4 ramp + booster jump (2026-11-18, MCR-10 cases 4/5 verified):**
  the dedicated jump on course 4 (A5) — three green booster records on the
  east-hill ramp face 28 pushing along the ramp tangent, a crest-cap lip at
  z 0.5 — is captured and replayable
  (`analysis/qa_harness/scenarios/c4_ramp_booster_jump.json`, retained
  original under ignored `analysis/raw/qa-harness/c4-ramp-jump/`). The
  official `compare` MATCHes raw pose, kinematics, `pos_z`, `vel_z`
  (car+0x748) and the booster push counter over takeoff (tick 735), the
  151-tick flight, landing (tick 887) and 510 post-touchdown ticks. The
  one divergence the baseline exposed was original-derived and fixed: the
  self-centering yaw snap `0x408982..0x408a50` is gated only on the latched
  steering target `+0x8a8` and smoothed steering `+0x894` being zero (no
  airborne/speed gate in x86), so it runs while airborne after touchdown;
  the native's extra `airborne_flag` gate froze the yaw one grid step in.
  The fix models the target latch of `FUN_0040d2b0` (stored every 6-tick
  call regardless of contact) and also resolved the bridge round trip's
  former tick-5639 divergence. The QA telemetry record moved to semantics
  version 2 (push counter `car+0xa54`; `vel_z` reads `car+0x748`), with the
  compare gating the new channels on the manifest version. See
  [course-4 jump evidence](../analysis/evidence/MCR-10-COURSE-4-RAMP-JUMP.md).

- **Course-4 manual bounce (2026-11-19, MCR-10 c4_bounce_replay):** the
  owner-reproduced huge bounce (deck touch at tick 2556, peak z 1.83 at
  2669-2671, landing at 2804) is captured
  (`analysis/qa_harness/scenarios/c4_bounce_replay.json`, 58 spans, 2820
  ticks; retained original/compare under ignored
  `analysis/raw/qa-harness/c4-bounce/`). The scenario fixture is verified
  against the owner's recorded trace (all 27 checkpoint digests replay
  bit-exact), and the input-latch phase is **excluded** as the divergence
  cause with instrument evidence: the original polls input on the same
  6-tick grid the native latches, the shim-injected masks match, the first
  mid-grid sliding turn matches to ~1e-6, and a new 512-byte v2 telemetry
  record streams the driver's movement/slope inputs (`car+0x8ac` etc.),
  which are bit-equal to the native's at the first divergence tick (823).
  Every movement block of `FUN_00408590` was re-verified term-by-term
  against the x86. The fresh 3,600-sample ORC1 session passes the turn
  and the post-death window. The earlier residual has no established cause.
  The off-map black-frame background (the native shows 42%
  black at tick 2670 where the original repeats terrain) is not yet
  addressed; the tile blitter `FUN_0044bd80` was decoded (clamped rows,
  per-row populated cell ranges, no wrap at the blit layer) so the
  repetition originates in the caller's camera math, untraced. See
  [course-4 bounce evidence](../analysis/evidence/MCR-10-COURSE-4-BOUNCE.md).
- `mcr_track_viewer` opens in the camera-aligned raster composed from DAT course
  tiles, using the observed camera for A1-A3 and a tile-coverage navigation
  start for other resources. Press `V` to open the inferred textured,
  low-angle terrain-following view, where the DAT course-face surface is
  visible by default; `G` switches to the higher survey preset. `--free-camera`
  starts in that survey, and `--low-view` starts low-angle.
  `M` toggles the face surface and `--no-mesh` starts 3D with the heightfield
  alone. Resources 0-34 map five in order per Liga. The native viewer stops at
  A1/G5 and does not expose unverified special-track
  candidates. The owner describes Moon as special campaign Liga H, reached
  only after deep progress; Moon is deferred from this A-G pass.
- Observed raster cameras are resource 0 `(5143,1925)`, resource 1
  `(5751,2261)`, and resource 2 `(5914,1463)`. Resources 3-34 start at a
  viewport selected from their own DAT map: the viewer chooses the viewport
  with the most referenced tile cells, breaking ties toward the map centroid.
  This navigation start is not claimed as an original game camera. Left-drag,
  arrow keys, WASD, Shift+arrows, and PageUp/PageDown pan the raster. Mouse-wheel
  and `+`/`-` zoom from 50%-400% around the viewport center; `R` restores the
  selected resource's observed camera or derived navigation start. `--raster-zoom`
  sets that zoom. `O` or `--overview` opens the full map using decoded RGB565
  tile pixels at the bounded 16/8/4/2/1-pixel-per-cell resolution, with empty
  references and unpopulated cells marked separately; a cyan outline marks the
  detail viewport and clicking a tile recenters it. This overview is a
  navigation aid, not an original display mode or a 3D reconstruction. In the
  detail raster, `B` or `--coverage-overlay` marks empty references magenta and
  unpopulated or off-grid cells gray while preserving valid tile pixels.
  Pressing `V` switches between raster and the selected 3D preset; low-angle
  is the default when entering 3D. `--free-camera` starts in survey. `G`
  toggles between survey and low-angle, while `--low-view` starts in
  low-angle. On each track, three color masks are tried to fit an affine map
  between indexed course-face XY and road pixels in the decoded tile
  image; all 35 current A-G fits pass F1 0.30. This is an inferred registration,
  not a recovered game UV transform. The coarse fit samples every fourth
  road-mask block and keeps full-point refinement; A1 remained byte-identical
  while one native launch completed 31.8% faster. With the tile texture on, a
  one-cell coverage mask makes empty/unpopulated cells and off-map areas slate
  blue on the 3D surfaces. Raster and source-grid diagnostics keep empty
  references magenta and unpopulated cells gray; the mini-map retains those
  markers. `T`
  off returns the elevation-color diagnostic. WASD moves across the heightfield, Q/E changes
  altitude, right-mouse movement turns the camera, and left-clicking a visible
  surface moves the camera above its nearest hit. While the DAT course-face
  surface is visible (the default), the picker considers both the heightfield
  and the diagnostic face surface;
  this does not establish the original face surface's draw role. This is a native
  viewer control, not original-game input behavior. Reset maps the raster
  viewport center through the fitted affine transform when available. Its
  heading follows a stable local direction from nearby visible DAT face
  triangles; when they do not define one, it falls back to the map-axis
  heuristic. This remains a viewer navigation aid, not an original camera
  pose. Coordinate axes start hidden
  and `X` toggles them. Switching back to the raster uses the inverse affine
  transform. Camera resets place the viewer above the sampled heightfield or
  the visible DAT face surface, whichever is higher. `G` or `--low-view`
  selects a 2.5-unit-clearance camera with a shallower pitch; low-angle WASD
  follows the rendered heightfield and visible DAT face surface while keeping
  that clearance. Q/E adjusts it.
  The source height grid now renders with four bilinear subdivisions per
  cell, so the navigable preview follows the recovered terrain-query surface
  more closely. This subdivision is a native-viewer choice, not an observed
  original draw detail.
  This remains an inferred navigation preset. The free-camera view also shows
  a live mini-map from decoded tile averages; its marker follows the camera
  through the existing inferred world-to-raster mapping, `N` toggles it, and
  clicking a populated cell with a valid heightfield projection moves the
  camera there; direct source-grid clicks can select any map cell. The marker
  disappears outside the populated map bounds. This is a navigation aid, not
  an original-game overlay. `--source-grid` opens a
  flat surface in direct DAT tile-grid coordinates, one world unit per map
  cell. `H` switches between that plane and the heightfield preview. `T`
  toggles decoded RGB565 source tiles; larger maps downsample each tile to stay
  within the 16M-pixel bound. The indexed DAT course faces are visible by
  default; `M` toggles them and `--no-mesh` starts with them hidden. When the
  face-to-road fit passes F1 0.30 and the source texture is available, the
  overlay samples the decoded tile texture; otherwise it remains the orange
  diagnostic mesh. This inferred native visualization does not establish the
  original road draw path, UVs, or material. Neither camera mode claims the
  original 3D transform. `K` opens a clickable 7-by-5 Liga A-G stage selector;
  `--stage-selector` starts with it open.
- At the observed A1 camera, the original/native background comparison now
  matches 294,400/294,400 RGB565 pixels after correcting cumulative prefix
  destinations. The observed A2 and A3 background targets also each match
  294,400/294,400 pixels. The background
  comparison excludes cars, HUD, and dynamic objects.
- A canonical-hash-checked Xvfb/Mesa sweep rendered all 35 confirmed resources
  and uploaded each source-tile texture. Maps exceeding full 16×16 resolution
  keep their tile imagery at a reduced per-cell resolution.
- Black-region metrics distinguish tile-covered black output, uncovered
  pixels, empty tile references, unpopulated map cells, and a viewport outside
  populated map bounds. All 35 A-G starting views currently have complete tile
  references (1,230/1,230 cells at the three observed cameras; 1,160/1,160 at
  the map-derived starts), with no unpopulated cells, empty references, or
  uncovered black pixels. Any black pixels in those views come from valid tile
  output. These coverage results do not establish original camera positions
  for resources 3-34. Rendering errors report row, column, and resource offset.
  The 3D preview uses actual height samples and decoded map textures. `M` now
  textures indexed DAT face records on all 35 A-G tracks through an inferred
  face-to-road registration. The original narrow road mask retains priority;
  two broader near-neutral masks recover the nine former fallbacks at F1
  0.370-0.502. The score remains an image-mask overlap, not an original UV
  match. Static scene objects and original materials are not yet rendered.
- The course tile path through `FUN_0044bd80` is partially implemented. A
  single A1 scene-boundary snapshot found one type-0 renderer matching the
  selected car and zero records in types 1-4; it provides no static scenery
  object to connect to the native 3D scene at that frame. The visible
  environment was already present before generic object submission. The
  original tile-to-world/camera transform remains unknown. The course face table is
  established on collision and spatial-query paths only. See the
  [course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md).
- Normal CTest runs deterministic MCR-06 stage-matrix marker and manual-text
  preservation checks without replaying ignored historical reports. The prior
  click-to-DAT-261 timing relied on mutable file metadata; the retained logs
  contain no event timestamp, so those elapsed-time claims are not independently
  reproducible. The archived trace and other evidence remain intact.
- Portable DAT, vehicle, course, tile-pattern, and graphics-free render-data
  libraries remain separate from SDL and filesystem services. The isolated
  headless Wine/Xvfb runner remains available for authorized original-game
  observations.
- One bounded in-process-observation feasibility check found no Frida CLI or
  Python binding and no `i686-w64-mingw32-gcc` executable in PATH. GDB remains
  available as the existing instrumentation path for ad-hoc traps; in addition,
  a freestanding 32-bit `dinput.dll` QA shim compiled deterministically via
  Clang/LLVM (`i686-pc-windows-msvc`, `llvm-dlltool`, `lld-link /Brepro`) is now
  integrated behind `--qa-shim-config` on [run-mcr03-wine.sh](../analysis/scripts/run-mcr03-wine.sh)
  and orchestrated by [mcr_qa_harness.py](../analysis/scripts/mcr_qa_harness.py)
  with both `MCR-ORIGINAL-REPLAY 1 1` / `OriginalVehicleState` CSV (`MCR-10`)
  and `MCRTRACE,2,1` (`MCR-09`) support, fail-closed false-start detection, and
  interactive chunked play (see [QA-HARNESS.md](QA-HARNESS.md) and
  [QA harness evidence](../analysis/evidence/QA-DIFFERENTIAL-HARNESS.md)).

## Next implementation milestone

MCR-11's executable inventory, reconciliation and preservation audit are
delivered in Draft PR #16 and are the current foundation for choosing work.
The prioritized investigations are in
[PRESERVATION-AUDIT.md](PRESERVATION-AUDIT.md#prioritized-shortlist-for-mcr-11);
they are future work, not blockers for the MCR-11 PR. The top items are the
course-24 reverse-phase drift and c4-bounce post-death window, the
dead-car/explosion path, D-10 shadow bounds, collision completeness (car-car,
obstacles, high speed), and checkpoint/lap generalization.

MCR-10 is **merged** (PR #13). MCR-09 is merged as PR #12; its owner-review
notes remain in [MCR-09 evidence](../analysis/evidence/MCR-09-VEHICLE-DYNAMICS.md)
and are not the current gate. `HANDOFF` carries only current state; dated MCR-10
detail stays in [MCR-10-HISTORY.md](MCR-10-HISTORY.md).

Next work, in priority order:

1. Reuse the [Versus comparisons](QA-HARNESS.md#same-seed-versus-comparisons)
   for controller changes. Extend original coverage to another crowded course
   or a natural long stall. Off-map background repetition during the course-4
   fall remains open.
2. Extend collision coverage beyond barriers: obstacles, high speed and
   height-aware cases.
3. Reduce the visual approximations: explosion renderer,
   `LAP`/colon sprites, status bar, banner mapping, minimap marker pixel
   compare, and the D-10 mid-flight shadow-edge residual.
4. Extend cross-course/model captures: Time Trial lap total beyond course 0,
   glue on a second record, second model/variant for the course-4 jump,
   theme-1/9 dust kinds, and snow/water off-road tables.
5. Keep the dated, cumulative MCR-10 record in
   [MCR-10-HISTORY.md](MCR-10-HISTORY.md) and update the MCR-11 audit when
   evidence or classifications change; do not accumulate new history in this
   handoff.

The owner manual test remains: run the Release live-drive build for 60–120
seconds and review tire visibility, both turns, steering release, reverse,
camera following, shadow attachment and reset. The MCR-09 static A1 scope and
its unresolved per-face lighting/full-frame parity remain historical; see
[MCR-08 evidence](../analysis/evidence/MCR-08-RACE-SCENE.md#a1-course-visibility-and-ground-footprint-2026-11-11).

## Open questions

- What original engine transform maps tile-map rows/columns to heightfield world
  X/Y? The viewer currently uses an image-to-face affine registration as an
  inferred visual placement.
- Which static scenery object has a traceable source resource, transform, and
  material/draw path suitable for the first native 3D addition?
- Do other camera positions, clip boundaries and tracks match the original
  background renderer?
- Which original camera states correspond to the map-derived starting views for
  resources 3-34?
- What are the original controlled driver's position/velocity units and the
  live values of `+0x8b8` and the other confirmed-width fields, and how do they
  map to the DAT raster camera?
- How are per-wheel skid pattern bytes initialized and carried across line
  calls, and which live span table, backing buffer, colors, randomized lifetime
  and fade rules govern the original skid compositor?
- What original input-slot defaults, braking/reverse transition, steering
  response, wheel angles and moving-shadow rules should replace the current
  native approximations?

## Reproduce and validate

```sh
# MCR-11 inventory (Ghidra required for the export; audit/tests do not need it)
bash analysis/scripts/export_mcr_inventory.sh
python3 analysis/scripts/mcr_preservation_audit.py --check
python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v

cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
python3 analysis/scripts/check_docs.py
actionlint .github/workflows/ci.yml .github/workflows/mcr06-protected-assets.yml
build/dev/mcr_race_viewer
build/dev/mcr_race_viewer --drive --course 0 --model 2 --variant 8
# course-4 ramp + booster jump (owner manual test: drive east, take the
# northeast curve, then west over the ramp boosters and jump):
build/dev/mcr_race_viewer --drive --course 4 --model 2 --variant 8
# differential re-check against the retained course-4 original capture:
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c4-ramp-jump/original \
  --out-dir analysis/raw/qa-harness/c4-ramp-jump/compare-recheck
# current-head focused rechecks (no Wine re-run):
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c3-drift-lean/original \
  --out-dir analysis/raw/qa-harness/c3-drift-lean/compare-final
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/bridge-c10 \
  --out-dir analysis/raw/qa-harness/bridge-c10/compare-final
python3 analysis/scripts/mcr_qa_harness.py compare \
  --original-run analysis/raw/qa-harness/c27-volcanic-ground/original \
  --out-dir analysis/raw/qa-harness/c27-volcanic-ground/compare-final
# full phase chronology and preserved screenshots:
# docs/MCR-10-HISTORY.md
build/dev/mcr_race_viewer --drive --record-original-trace /tmp/a1-original-drive.mcrtrace
build/dev/mcr_race_viewer --drive --original-drive-replay /tmp/a1-original-drive.mcrtrace
build/dev/mcr_race_viewer --drive --original-drive-live-replay /tmp/a1-original-drive.mcrtrace
build/dev/mcr_race_viewer --legacy-drive --legacy-record-trace /tmp/a1-legacy-drive.mcrtrace
build/dev/mcr_race_viewer --legacy-drive --legacy-drive-replay /tmp/a1-legacy-drive.mcrtrace
cmake --preset release
cmake --build --preset release --target mcr_race_viewer
build/release/mcr_race_viewer --drive --course 0 --model 2 --variant 8 \
  --record-original-trace /tmp/a1-release-original.mcrtrace \
  --drive-diagnostics --drive-diagnostic-trace /tmp/mcr10-original-live.csv
build/release/mcr_race_viewer --drive --original-drive-replay \
  /tmp/a1-release-original.mcrtrace --drive-diagnostics
```

The race viewer uses the local DAT and pinned executable paths by default;
`--dat` and `--exe` override them. Keys `0`–`7` select vehicles,
comma/period select courses, `R` resets A1, and `P` toggles the inspection
orbit. See `--help` for the other diagnostic options.

Viewer controls and capture instructions are in
[MCR-07-TRACK-WORLD-VIEWER.md](MCR-07-TRACK-WORLD-VIEWER.md). Test categories
are documented in [CONTRIBUTING.md](../CONTRIBUTING.md#test-categories).
Asset-dependent tests clearly skip when local canonical files are unavailable.
For owner review, run the Release live-drive command for 60–120 seconds. Check
both turn directions on representative A1 curves, coasting, braking/reverse,
keyboard response, shadow attachment and reset. The exit summary reports
processed/capped time, catch-up drops, frame-clamped wall time, frame/render
latencies and rendering stages. The fixture replay is unpaced and is for
repeatable image/performance comparisons; `--drive-live-replay` instead applies
its tick-indexed inputs to the live 120 Hz scheduler and is still not a
keyboard/input responsiveness test.
In drive mode, the controls are W/Up, S/Down, A/Left, D/Right, R and Escape;
the optional trace is written when the drive window closes.

## Environment limits

- Keep original executables, extracted assets, and runtime captures in ignored
  local directories. Do not publish or commit them.
- Original-runtime experiments use the isolated headless runner only. A failed
  isolation smoke test is a stop; do not fall back to the host display.
- Run local builds and tests before committing, pushing, or opening PRs. Draft
  PR remote checks are skipped and do not count as verification.
- The canonical-asset protected workflow still targets its dedicated
  `[self-hosted, linux, mcr-private-assets]` label and
  `original-asset-validation` environment. Checked read-only on 2026-11-20:
  GitHub reports no environment of that name and no runner with that label;
  the generic M910q runner does not satisfy it. The protected path therefore
  remains unexercised remotely.
- Automatic CI depends on the repository-scoped M910q runner, Docker
  job-container support, the runner's CPU `0-1` affinity, and the external
  cross-repository mutex. The workflow enforces one job, two parallel compile
  processes and serial CTest, but it does not replace those infrastructure
  controls. See [CI.md](CI.md).

## History and evidence

[FUNCTION_MAP.md](FUNCTION_MAP.md) tracks per-function status;
[COMPARISON.md](COMPARISON.md) defines fidelity claims;
[DEVIATIONS.md](DEVIATIONS.md) records intentional gaps. Dated MCR-07 runtime
traces and artifact hashes remain in the
[course-world evidence](../analysis/evidence/MCR-07-COURSE-WORLD.md) and
[track inventory](../analysis/evidence/MCR-07-TRACK-INVENTORY.md).

## 2026-11-23 MCR-11.1 current state (Draft PR #17)

- Full 640x480 original capture: 17th fail-closed shim hook at `0x43d45e`
  (`frames_full`), pre-HUD capture retained. Harness export and exact-tick
  native replay are unchanged.
- HUD: run-coded sprites 198..225/233..252, corrected `{rows,width}` header (2026-11-29: height is `word0`),
  minimap slice decode and marker, timers/lap/best time, status strip and
  quantised health bar, countdown lamp stages, false-start banner (DAT 240,
  (256,40), red) with measured 120-tick blink phase, hidden-vehicle yellow
  chevron from renderer visibility runs.
- Destruction: `FUN_00410460` 14-particle burst, `FUN_004103a0` integration,
  `FUN_004106a0` ground kill and `FUN_004106e0` type-0 scene-record submission
  are recovered. The type-0 objects are meshes: five static debris meshes are
  decoded from the pinned executable (`FUN_00416a30`/`FUN_00416b40`), and
  object 10 is an 18-face/16-vertex dark debris sphere; objects 11..13 use
  captured A1 vehicle component groups. The real fireball is a type-1 sprite
  record selecting a frame from the 25-frame `BM15` bank in DAT resource 357
  (`FUN_00401410` decoder); the fitted overlay is only a missing-bank fallback.
  Original scene-object `+0x184` matrices for objects 7..13 were sampled across
  125 snapshots; object 7's `+0x204` transform at tick 146 is reproduced
  within `1e-4`. The default A1 debris path is pixel-identical to the
  all-object diagnostic on 125 dense frames. The post-palette mean
  full/effect/fireball/debris-above/debris-right MAE is
  `0.3307/0.1680/0.1135/0.2814/0.0792`, down from
  `0.3332/0.1935/0.1245/0.3150/0.1704` before palette correction. The
  remaining effect residual peaks at tick 231; textured-face shading and edge
  differences remain. The full-frame metric includes the native-only false-start
  banner. The presentation pose is frozen from `TimeTrialSession` destruction
  state, and the replay shadow now receives velocity before the burst.
- Hidden-vehicle arrow: `FUN_00423c50` projected-extent gate,
  `FUN_004215c0` per-frame propagation, the positive-alpha draw branch, and
  `FUN_004201b0` alpha update are traced to x86 instructions. The dense
  98-frame course-0 comparison has arrow ROI mean MAE `0.9856`; 44 one-tick
  transition states match original/native `view` and alpha, including gate
  clear at tick 1721, alpha 7 at 1750 and no draw at 1751. Course 10 includes
  nine wider captures (mean arrow ROI MAE `0.7128`), eight middle-negative
  frames and a 23-state sample; the negative gate remains clear for 141 exact
  native ticks. The view gate clears at 1721 while the original arrow continues
  its fade. Native anchor visibility is a bounded approximation of original
  projected-extent testing at viewport edges; the internal 3D pivot and
  full-window pixel parity remain unresolved.
- Validation: `cmake --preset dev && cmake --build --preset dev && ctest
  --preset dev --output-on-failure` passed 56/57 tests; one capture test skipped
  because its local MCR-08 vertex capture is absent. The corresponding `core`
  configure/build/CTest passed 52/53 with that same skip. Python discovery
  passed 160 tests with two skips. `check_docs.py`, the preservation audit check,
  and `git diff --check` passed. The exact 125-frame full-frame comparison
  script `analysis/scripts/compare_mcr111_hud_frames.py` covers destruction at
  original ticks 137..369 and native ticks +1. The refreshed arrow comparison
  covers 98 course-0 frames at native ticks +1, plus the course-10 samples
  above.
