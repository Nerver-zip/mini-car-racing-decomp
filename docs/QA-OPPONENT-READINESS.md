---
title: "Differential QA before opponent AI"
summary: "Work packages, scenario matrix and acceptance evidence for moving from scripted drivers to the first opponent."
category: plan
status: current
tags:
  - qa-harness
  - roadmap
  - verification
  - opponents
---

# Differential QA before opponent AI

## Decision to make

Can we replace the source of P1's commands and still tell whether the first
wrong result came from a decision, input sampling, a simulation update or
the order of shared events? The first target is **one driving opponent on
a verified course**. Keep the other participants scripted until their
respective checks pass. Use the [evidence log](../analysis/evidence/QA-STATE-ORACLE.md)
for measured results. The baseline describes the start of this work.

Use the [harness protocol](QA-HARNESS.md#differential-state-oracle),
[comparison rules](COMPARISON.md#state-comparisons) and
[MCR-13 matrix](../analysis/evidence/MCR-13-PARITY-MATRIX.md) as the
authoritative sources for commands, claims and item coverage. Keep the
broader MCR-13 acceptance checklist open where evidence is missing.

## Baseline at PR #24, commit `ad9788b`

| Existing evidence | Remaining risk |
| --- | --- |
| [ORC1](../analysis/evidence/QA-STATE-ORACLE.md) compares 58 native fields over seven independent Time Trial replays and 16,040 updates. Original repeats add one RNG word. | P0 only. Bounded replay passes while strict native comparison differs at sample zero. |
| [Fun adapter](../analysis/qa_harness/fun_oracle.py) checks eight full prepared windows and 142 updates of R225. | It requires a prepared pose. Ammo is P0-only, some clocks are optional, shots are grouped by owner and the capture holds at most eight. R225 lacks rear data from tick 641. Legacy refill data lacks a capture-time hash. |
| [Natural two-car contact](../analysis/evidence/MCR-13-NATURAL-CONTACT-ORDER.md) has 143 matching rows after a step-order correction. | The narrow replay does not certify independent grid startup or the entire production loop. |
| [RNG leaf](../analysis/qa_harness/rng_oracle.py) matches return and state for 65,536 distinct inputs. | An extra draw or a different caller during a race can still produce a wrong decision. |

## Delivery order

Ship one reviewable result at a time. Land or rebase on the reviewed
oracle foundation first. **Start with H1 and the two-car case in H2.**
Run H3 against cached driving references while preparing Fun captures.
H4 and H5 extend H2. H6 consumes their evidence. Split fixes found by a
scenario into small regression PRs when needed.

As soon as H2 can record controls, perform the observation-only part of
H6 on one ordinary race. This tests whether the proposed command boundary
is valid early enough to change the recorder before collecting the full
matrix. Keep gameplay changes for AI outside this plan.

| Work package | Deliverable | Exit test |
| --- | --- | --- |
| H1. Evidence integrity | A versioned Fun run contract and an explicit list of required scenarios | A complete run is accepted. Every corrupt or incomplete variant below is rejected. |
| H2. Independent drivers | A headless replay from the starting grid with separately timed P0 and P1 commands | Two independent original runs, native replay and a production-path check agree for the natural contact and its control. |
| H3. Physics and lifecycle | Regression cases for the open driving boundaries | No unexplained divergence in the mandatory driving windows, through the first valid update after recovery. |
| H4. Shared state | Complete pools, ordered events and per-stream RNG traces | A changed owner, slot, event order or draw is detected at its first occurrence, even with equal final scores. |
| H5. Equipment and multiple participants | Per-driver coverage and a three-driver interaction | The equipment matrix and scripted two- and three-driver cases pass with explicit evidence classes. |
| H6. Opponent handoff | Command recording, substitution test and one reproducible readiness report | A fresh checkout can run the synthetic checks. An authorized checkout reproduces every required original comparison and the P1 substitution test. |

### H1. Make incomplete evidence impossible to promote

1. Extend the [purchase runner](../analysis/qa_harness/fun_purchase_contact_run.py)
   and the existing oracle CLI. Reuse the typed [comparison engine](../analysis/qa_harness/state_oracle.py).
   Preserve the ORC1 reader and `mcr.fun-pair.v1`. Give the new Fun capture
   and native export an explicit version and checkpoint definition.
2. Record the executable, DAT, shim, config, profile, input plan and every
   required output hash at capture time, including `fun_refill.bin`. Bind
   exports to the manifest, native binary, schema and policy. Verify the
   isolated runner, clean exit, restored profile and distinct run IDs.
3. Declare mode, track, roster, actual loadouts, seeds, render stride,
   tick range, expected phases, mandatory channels and required events
   **before** comparison. Classify input-only, prepared, original-command
   replay and single-step cases separately. Reject undeclared state writes.
4. Recapture R225 through its declared final tick **780**, including rear
   records after 640. The archived configuration enabled the channel
   without overriding the [shim](../analysis/qa_harness/shim/dinput_qa_shim.c)
   default of 640. Generate `FUN_REAR_TRACE_END=780` from the scenario.
   Validate each channel's start and end before launch. The existing rear
   window starts at 498 and caps at 2000. Extend it for grid-to-finish
   coverage instead of silently shortening the comparison.
   Require all 282 updates from 499 through 780 inclusive. Keep the old
   prefix labelled partial. Recapture remaining legacy cases before counting
   them in the new required suite. Preserve historical results separately.
5. Inject stale and swapped files, copied run IDs, missing final ticks,
   duplicate rows, changed roster, bad input polls, empty channels, NaN,
   overflow and truncated pools. Check failures with a precise reason.
   Include a valid empty pool with an explicit zero count as a control.

### H2. Drive the production update with scripts

Start from the plan behind `mcr13-mine-natural-a`. Reuse the existing
P0/P1 key scripts and garage route. Have both sides build the grid, car
parameters and inventory from the same configuration. Compare initial
state before movement. Supply only declared initial seeds and controls
after setup. No post-step pose, health, target, RNG or slot corrections.
If the reference requires a state write, retain it as a prepared case.

Expose one portable per-update path used by the
[runtime](../src/app/native_original_drive_loop.cpp) and the headless
producer. Reuse [CombatScenario](../include/mcr/simulation/combat_scenario.hpp)
and the existing hosted participant code where they agree. First compare
their outputs to locate real differences. Share the differing production
steps instead of adding a second QA simulation. Keep SDL, files and Wine
outside the portable update. The default solo session stays unchanged.

Record raw request, sampled controls and applied controls per participant.
Cover countdown, the six-update human input cadence, held and released
keys, steering, brake, reverse and disabled input. Verify the actual latch
phase by mode. Do not apply the Time Trial countdown or human polling
cadence to AI without evidence.

Use a post-update snapshot every tick. Add diagnostic samples around input,
motion of all cars, pair contact, ground and barrier response, object and
projectile processing, and score or respawn publication. Confirm their
actual relative order for the selected mode against the
[race path](RACE-PATH-MAP.md) and original trace. Keep a within-tick
sequence number so simultaneous effects remain distinguishable.

### H3. Revalidate physics where it can change a decision

Keep the seven ORC1 cases as controls. Reproduce the following historical
leads on the current build before deciding whether to change any code.
The old tick numbers are search hints. Record the first current mismatch
using both the absolute sample and the driving tick.

| Case | Required observation |
| --- | --- |
| Course 24 reverse, near driving tick 223 | Speed sign, latched request, applied acceleration, heading, grip and recovery through forward motion. |
| Course 4 bounce, near 823 and 2803 | First turn with full grip, contact and slip, damage, inactivity and return to control. Extend the recording if recovery is missing. |
| Course 3 drift and course 21 ice | Surface, lateral response, steering and recovery on a returning grip transition. |
| Course 0 lap and course 10 bridge | Ordered checkpoint progression, lap, finish lock, layer and route identity, including an approach that must not advance the lap. |
| Two moving cars | Approach, separation, barrier and a high-speed contact with and without the purchased Ram-Booster. Compare both cars, including the signed attribution clock. |

At the first failure, retain the failing trace, inspect the writer and
caller in the pinned instructions, add a small regression and replay the
affected case plus the seven controls. Use single-step comparisons for
isolated arithmetic only when they shorten diagnosis. Never relax a budget
to absorb a different branch, target, layer or event tick.

### H4. Preserve ordering and randomness

| Channel | Capture and comparison | Negative control |
| --- | --- | --- |
| Participants | Stable ID and active slots, model, levels, position and velocity XYZ, orientation, surface, layer, lap, progress, timers, health, score, cause, protection, effects and every equipped slot for every driver. | Swap P0 and P1 or change one P2 charge. |
| Projectiles | Verify capacity from the pinned build. Record every active slot, global iteration and owner order, lifetime, motion, layer, masks and contact or expiry. Capture selected face, edge and target for diagnostic runs. | Exceed the old eight-record limit, then truncate or reorder one row. |
| World objects | Cover all [600 slots](../analysis/evidence/MCR-13-REAR-POOL-LIMITS.md), including pickups, static objects, flags and rear items. Compare occupancy, identity, allocation, replacement, eviction, refusal and expiry. | Reuse a slot or exchange two same-tick contacts. |
| Events | Compare tick, phase, sequence, kind, actor, subject and payload. Include input rejection, contacts, damage, objective transfer, destruction, respawn, lap and finish. | Swap two events with unchanged final state. |
| RNG | Separate gameplay word `0x46f1ec` and counter `0x46f1f0` from cosmetic word `0x470c4c`. Record stream, caller, ordinal, pre-state, return and post-state. Map original callers to native events with evidence. | Omit a draw, insert a draw or exchange two consumers with the same ending state. |

Match slots by observed lifetime and allocation identity when physical
storage differs. Retain global processing order. Never sort away a
discrepancy. For large pools use an initial full snapshot plus deltas only
after round-trip tests reproduce an uncompressed trace. Missing deltas,
lost events or recorder overflow invalidate the run.

Fun seeds can vary across launches. Verify the seed source and capture it
before the first consumption. Repeat with the same declared initial clock
and seeds. Check both a fresh launch and a restart without reseeding,
including a pickup replacement and a flag transfer. Record any controlled
seed as setup. Keep rendering stride fixed. A repeat must agree exactly
on all declared states and ordered events. Qualify cosmetic-only mismatches
separately after proving they cannot influence gameplay.

### H5. Minimum scenario matrix

Each row needs a named scenario, participant count, required event and
control, start and end ticks, evidence class and regression command. A
recording in which the event never occurred cannot pass that row. Reuse
the [equipment inventory](../analysis/evidence/MCR-13-EQUIPMENT-INVENTORY.md)
for item identities. Append coverage to the existing matrix.

| ID | Required cases | Exit evidence |
| --- | --- | --- |
| N1 | Two-car world-41 Deathmatch. Reproduce the natural approach, first contact near 584, barrier interaction near 628 and a no-contact control. | Independent grid-to-end replays. P1 moves using its own controls. Both cars' controls, health, velocity and cause agree. |
| N2 | Exchange which driver acts first. Exercise an actual garage purchase, simultaneous actions, moving contact, loss of control, destruction and reactivation. | Independent two-driver runs through renewed input. Compare both inventories, protection, attribution, score and timers. |
| N3 | Three moving drivers, two owners, target change and persistent multi-car interaction. Add a synthetic eight-participant boundary test. | Independent three-driver run with global slot order and masks. Keep prepared R219 as a diagnostic. Eight-driver native tests prove capacity handling only. |
| N4 | Natural Ammo Up and Armor Up, flag capture or loss, Keep scoring, restart and a consecutive match. | Independent event and RNG streams across transitions. Include a no-refill control and a replacement. |
| E1 | Front IDs 0–8, fragment ID 9, rear IDs 0–4, Nitro, Jumpjets, Active Armor and Ram-Booster. | For each item, one complete differential activation-to-outcome window and a rejection or expiry control. Include slope, layer transition and moving-target cases across the set. |
| E2 | Engine, tires and armor across eight models and levels 0–5. | Exhaustive native parameter tests, original comparisons per model at baseline and extremes, plus mixed levels isolating each modifier. Report observed combinations separately. |
| E3 | Attribution cutoff on adjacent ticks, hazard after another driver's damage, protection, zero versus negative health, destruction and respawn. | Compare both sides of each branch, including the driver credited and first controllable tick. |
| E4 | Mixed object order, more than eight active shots, full-pool allocation, refusal, replacement and fragment expiry. | Complete captures with explicit capacity and active counts. Exercise a naturally busy window and prepared boundary cases. |

N1–N4 require input-only scenarios. E1–E4 permit prepared boundary cases
with declared writes. Keep natural saturation, unobserved equipment
combinations and blocked terrain cells visibly open. If a missing case
changes a required control, state transition or decision input, it blocks
that scenario. Never count a prepared result toward a natural row.

### H6. Prove the handoff to an opponent

1. Select one race course with validated checkpoint and lap behavior. Use
   the [coordinator map](RACE-PATH-MAP.md) as a lead. Verify the actual
   opponent call site, eligibility, update cadence, reads and writes in
   the canonical build. Verify whether an opponent uses the human command
   path or writes other state. Record any additional writes explicitly.
2. Define a portable observation and command boundary per driver. Start
   from proven reads such as pose, route progress, nearby participants and
   available actions. Include only fields supported by evidence. Preserve
   sequential visibility when a later driver sees an earlier driver's
   update. Prevent reads of future state.
3. Record two scripted drivers in a native race. Replay P1 through
   the proposed opponent entry point with identical P0 input. Require
   bit-identical native snapshots and events on the same build. Perturb
   one accepted P1 command and check the first changed tick and entity.
   Verify that removing the extra driver leaves solo regressions unchanged.
4. Capture an original race with one computer driver if the mode permits.
   Otherwise record the actual grid and replay every additional driver's
   decisions so their interactions remain observable. Replay only the
   recorded decisions and verified side effects from the agreed boundary,
   with identical initial state and P0 inputs. Compare observation, decision
   outputs and resulting physics separately. If the routine consumes RNG,
   account for each draw. Do not inject later vehicle states. Require a
   full lap with progress and one interaction. This is evidence for the
   boundary and downstream behavior. It leaves the algorithm unverified.
   If no computer-controlled race is accessible, report this check as
   unverified and retain the scripted test as separate evidence.
5. Deliver the first opponent task with a known replay, a decision trace,
   the earliest verified writer and an explicit list of unknown inputs.
   Initially compare proposed decisions offline while the recorded ones
   drive the race. Enable live decisions only after that comparison passes.

## Daily workflow and final decision

The following commands work on the oracle branch today. The local suite
requires the authorized captures for meaningful differential validation.

```bash
cmake --preset core
cmake --build --preset core --target mcr_state_oracle mcr_fun_pair_replay mcr_fun_grid mcr_versus_replay mcr_damage_oracle mcr_pool_oracle
ctest --preset core -R '^state-oracle-' --output-on-failure
python3 analysis/scripts/mcr_qa_harness.py oracle --schema
python3 analysis/scripts/check_docs.py
python3 analysis/scripts/mcr_preservation_audit.py --check
```

Use `python3 analysis/scripts/mcr_qa_harness.py oracle-suite --profile PROFILE`
with one of the three profiles below. The [suite documentation](QA-HARNESS.md#run-a-comparison-suite)
covers filters, private capture roots and return codes.
Keep the case list versioned in source and the captures private.
Select individual cases during diagnosis. A case filter cannot produce a
full certification. Preserve the CLI's exit codes of 0 for a completed
pass, 1 for divergence and 2 for invalid evidence. CTest uses 77 for
absent optional data. A required data gap fails certification.

| Profile | When | Result |
| --- | --- | --- |
| Synthetic | Every CI run in dev and core | Contract, mutations, command substitution, capacity and missing-data handling without game media. No Wine or Unicorn dependency. |
| Cached | Every simulation edit | Run affected cases first. Before review, run all required cases against a freshly built producer. Cache verified inputs only. |
| Certification | New observation protocol or final handoff | Run independent original repeats after any shim, checkpoint, input or projection change. Revalidate the exact candidate commit with both presets, local assets, Python, docs and audit checks per [AGENTS.md](../AGENTS.md). |

For capture, require the isolated Wine runner, successful Xvfb and Xauthority
smoke, network isolation, read-only canonical media, a bounded session
and profile restoration. Stop on isolation failure. Keep all media,
memory dumps, traces and run reports under ignored local paths. Publish
only sanitized summaries and reproducible commands.

Use existing exact rules for discrete state, counts, fixed-point values
and ordered events. Keep explicit per-field floating rules, the first
different bits and the first out-of-budget difference. For each required
case report the producer and reference identities, schema, policy, range,
entities, event counts, matching prefix, maxima, first divergence and
time. Report both total and completed cases. An absent case, a skip,
an invalid capture, a shorter prefix or a missing required event prevents
certification. CI skips remain visible. Never reuse a prior success as
the current result.

Measure the median of three cached runs on the same host. Track capture,
build and replay separately. Compare the unchanged seven-route subset
against its own baseline. Keep the short feedback loop by verifying the
DAT once per batch and collecting detailed diagnostics on the first
failing window. Never reduce tick coverage for speed.

### Current coverage

The [Fun contract](QA-HARNESS.md#fun-capture-v2) and synthetic mutation
tests cover H1 for the declared channels. N1 and its control pass from
the grid in independent native runs and strict original repeats.
The [ordered pair and RNG checks](../analysis/evidence/QA-STATE-ORACLE.md#n1-cosmetic-sequence-and-intermediate-contact-states)
cover two unshielded drivers within the probe radius. The [route and command checks](../analysis/evidence/QA-STATE-ORACLE.md#route-progress-and-the-first-recorded-opponent)
cover the recorded P1 driving boundary, a native substitution and its
negative control. E2 covers every level tuple through isolated original
arithmetic. [N2 and E3](../analysis/evidence/QA-STATE-ORACLE.md#two-driver-actions-and-recovery)
cover two-driver action order, credit and renewed control. The [shared-state checks](../analysis/evidence/QA-STATE-ORACLE.md#shared-state-and-equipment)
cover global shot order, two streams, world slots, three moving drivers,
equipment, pickup controls and two consecutive Keep grids. The
[window index](../analysis/evidence/MCR-13-PARITY-MATRIX.md#opponent-readiness-windows)
lists the evidence class and replay keys. In original Fun the restart
is a same-course relaunch from the results flow. The native reset
shortcut has its own tests. Full pools are isolated trials.

### Readiness checklist

- [x] H1 validates every required channel and rejects corrupted evidence.
- [x] H2 and H3 reproduce independent driving, contact, recovery and finish.
- [x] H4 accounts for every gameplay draw and ordered event in the matrix.
- [x] H5 reports every mandatory N and E row with its required evidence class.
- [x] H6 reproduces a computer driver's recorded decisions through the
      production update and isolates a deliberate command difference.
- [x] The exact candidate passes both local presets and the authorized
      certification suite. Publish denominators, skipped checks and
      remaining limits in the evidence note and [handoff](HANDOFF.md).

The [measured result](../analysis/evidence/QA-STATE-ORACLE.md#readiness-validation)
supports the [offline P1 comparison](QA-HARNESS.md#recorded-versus-decisions)
on Easy course 0. Repeat the gate on subsequent candidates.
The [MCR-14 comparisons](../analysis/evidence/MCR-14-CPU.md) extend H6
to offline and autonomous checks, including difficulty and front fire.
V7–V9 check the course 4 holdout, seven-computer launch, purchases and
rear activations separately. The [same-seed checks](QA-HARNESS.md#same-seed-versus-comparisons)
add late full-grid combat, destruction, respawn and the next grid after
a CPU win. The [CI regression](CI.md#seeded-versus-regression) covers
setup, launch and the fatal refresh with no original assets.
Championship remains separate. Pixel equality, audio mix, every
terrain combination and wider Unicorn coverage remain parallel work
unless they alter a required gameplay result. Readiness applies to the
declared scenarios only.
