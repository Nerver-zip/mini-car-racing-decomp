---
title: "MCR-14 CPU opponents and Versus"
summary: "Baseline audit, decision protocol, parity matrix and iteration history for native opponents."
category: evidence
status: current
tags:
  - opponents
  - qa-harness
  - reverse-engineering
---

# MCR-14 CPU opponents and Versus

## Baseline

The [milestone](../../docs/ROADMAP.md#mcr-14--native-cpu-opponents-and-versus-in-progress) starts at main `649743576f4ed592857318a9d2bea104618cf783`.
On 2026-12-12, `git ls-remote --heads origin` showed main and the combat branch.
`gh issue list -s all` and the all-state milestones API returned no entries.
The all-state PR list ends with merged #22 (MCR-12), #23 (MCR-13) and #24
(oracle). The roadmap and historical goal files have no competing MCR-14
assignment. Championship remains separate.

Verified locally with `sha256sum /mnt/asphalt/{AsphaltDuell.exe,datfile.dat}` in this order.

```text
75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af
0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4
```

Linux, GCC 16.2.1, CMake 4.5.1, binutils 2.47, Wine 11.23, gh 2.106.1,
Python 3.14.10 and the private oracle environment (Python 3.13.18,
Unicorn 2.1.4). The last preserved unfiltered report at
`c6df57ee1fae16476b439d3a236f2701227eb4b6` is
`readiness/head-certification.json` under ignored `analysis/raw/qa-harness/`,
SHA-256 `ce1da681c663e4617e02100cea799a3c3d858606fb8187511d40ec12987499c7`.
It records 74/74, certified, H1–H6, N1–N4, E1–E4, including 11 strict
repeats. The [readiness boundaries](../../docs/QA-OPPONENT-READINESS.md)
apply to those windows only.

**Observed at baseline.** The Versus sliders and radios in
`native_frontend.cpp` feed `frontend_navigation.cpp`. The local course
selector launches one-human Fun or returns an unsupported-mode notice
for Versus. The graphical `native_original_drive_loop.cpp` can host
extra Fun participants through explicit options. Its solo objective,
pickup, attribution and shared projectile systems have no opponent
decision source. The separate `mcr_versus_replay` builds two model-0
cars from DAT, feeds recorded inputs to `RaceDrivers`, shares motion,
contact and checkpoint code, and rejects buttons and inactive cars.
No native Versus race was playable at baseline.

## Comparison protocol

All times below are coordinator calls. Grid is −2, initialization −1,
then 0 through 4000 inclusive for the lap. Require exact command bits
(including signed zero), branch, segment, timer, actor, event order and
RNG identity. Retain the [Versus replay](../qa_harness/versus_replay.py)
per-field budgets for continuous state. Compare the observation before
motion separately from the decision and the post-update state. A missing
interaction, lap, lock, tick, channel or independent repeat invalidates
the corresponding claim.

```sh
qa=analysis/scripts/mcr_qa_harness.py
python3 "$qa" oracle-suite --profile certification --build build/core \
  --case commands-versus --case computer-lap --case repeat-computer-lap \
  --case p1-substitution --json
```

## Parity matrix v1

Rows V1–V3 use Versus Easy course 0, local P0 and computer P1, one lap,
model 0, seed 10000 and stride 20. The exact menu script and masks live
in [versus_capture.py](../qa_harness/versus_capture.py). V1 uses the
higher money setting, V2 and V3 the 11,000-credit setting (R21). Core producer SHA-256
`66cecc4b27f2b46d320e699a7681efd4eedbe62683fcd5ac5a8da67fc0e58c65`.

| ID and class | Original ID | Case at 6497435 | Result and limit |
| --- | --- | --- | --- |
| V1 observation | 20261212T051228Z-2768716 | commands-versus | 242 refreshes, 720 holds. Acknowledgement clears at 796 and 920 remain outside the driving replay. |
| V2 original commands | 20261212T051932Z-2775363 | computer-lap | 4,003 states, first contact 404, 88 damage requests. First bit difference P0 forward X at grid, no out-of-budget difference. |
| V2 strict repeat | 20261212T054334Z-2793087 | repeat-computer-lap | 4,003 exact semantic samples with 4,002 decisions. |
| V3 native script | V2 inputs | p1-substitution | Identical snapshots and events. Zeroing P1 throttle at 360 first changes P1 X at 360 by 6.33833e-14. |

## Iteration index

| Round | Hypothesis and command | Old → new | Outcome |
| --- | --- | --- | --- |
| 1 | The recorded boundary still isolates P1. Run the four-case command above. | 6497435 → 6497435 | V1–V3 passed 4/4, exit 0, filtered and uncertified. [Previous evidence](QA-STATE-ORACLE.md#route-progress-and-the-first-recorded-opponent). |
| 2 | Record CPU1 before/after and run the offline controller with the recorded commands. | 6497435 → working tree R2 | Original-input decisions agreed. Native grid had zero lateral threshold instead of 9 and an early up vector. First steering mismatch at 1772, 0x393b7ab6 versus 0x393b7ab5, then 1800 and 2752, 12 mismatched calls including holds. Retain private round2.json. |
| 3 | Group rotated offsets before adding the turning center. | R2 → R3 | Diagnostic replay removed all 12 differences. P1 Y error at 1772 fell from 5.995e-13 to zero. See rotation evidence below. |
| 4 | Compare both observation streams, repeat, replay and perturbation. | R3 → R4 | All five checks passed. Producer 7e9aa23c450f0879f70593bea7e37e0473399284e02a432a3c24ff7450e2d3a7. |
| 5 | Give live P1 only the native simulation. | R4 → R5 | All 4,002 projected decisions agree. First contact 404, 88 damage requests, lap 3104, finish lock reached. Producer 360969e0054984aea5cefefc18d89440a13998b7125e8574290b4ccb3183ebdc. |
| 6 | Insert the shared front-shot manager and inactive driver pass. | R5 → R6 | Easy live passed again, no shots. |
| 7 | Attach the ordinary course selector and finish classification. | R6 → R7 | Initial configure lacked the new result test source during development. Build retried in R8. |
| 8 | Extend the same offline/live checks to Medium and Hard with front requests and ordered shots. | R7 → R8 | Easy passed. All three controllers agreed on original observations. Medium first exceeded budget at P0 VX 1808. P1 steering then differed at 3028. Hard first differed on P0 cause at 3067. |
| 9 | Restore stored norm and activation source reset. | R8 → R9 | Build caught a missing local declaration during tactical integration. No comparison credited. |
| 10 | Rerun the complete offline/live windows. | R9 → R10 | Six passes, V4–V6. The independent Medium repeat first rejected different plan hashes. Only the repeat provenance marker differed. |
| 11 | Validate each plan against its own SHA-256 and require the declared false → true repeat marker as the only change. | R10 → R11 | Medium and Hard repeats pass. Initial frontend run missed the centered window on a 1024×768 display, then reached relaunch on 640×480 but lacked the new diagnostic log. |
| 12 | Run the isolated frontend script on 640×480 with diagnostic output and minimum money. | R11 → R12 | Easy one CPU and Hard seven CPUs passed launch, pause, resume, cancel and relaunch. Original comparison of the larger grid remains open. |
| 13 | Add the signed rank exchange sort, shared action edges, wheel emitters and setup word. | R12 → R13 | Synthetic checks of order and same-tick ties. [Result evidence](MCR-14-RESULTS.md). |
| 14 | Reject stale observation, setup and target pointers, then repeat V4–V6 offline and live. | R13 → R14 | 6/6 passed, including launch, ammunition and reactivation transitions. |
| 15 | Rebuild the core focused targets together following the overlapping development builds. | R14 → R15 | 17/17 including inventory, collision pass, synthetic and local replay. Previous crashes did not reproduce. |
| 16 | Add Versus initial objects, definition 5 and key 418. | R15 → R16 | Compile failures on missing integer header and read-only contact overload. |
| 17 | Rebuild the contact tests. | R16 → R17 | Caught stale contact field name while integrating latch changes. |
| 18 | Separate mode-zero placement counts, preserve the Fun multiplication and rebuild. | R17 → R18 | Combat cues, vehicle collision pass and CPU driver passed. |
| 19 | Move profile, loadout and pickup setup into a common path. | R18 → R19 | Built release sweep and offline shadow. The latter checked 2,814 calls on the original eight-car observations. No live setup claim. |
| 20 | Integrate positional audio, cluster expiry and pickup clocks. | R19 → R20 | Three focused core tests and development frontend build passed. |
| 21 | Check money against purchases and extend projection to setup and inventory. | R20 → R21 | Corrected the 10,000 attribution for original x=386, distinct from R12’s native x=380. Preserve failed max-grid repeat (missing screen and different shim). |
| 22 | Extend the observation decoder and add equipment sampling. Run frontend smoke with zero computers, four laps. | R21 → R22 | Launch, pause, resume, cancel and restart passed. |
| 23 | Test the extended protocol and start Clang sanitizer build. | R22 → R23 | Six synthetic checks passed. Build interrupted by missing roster source, no sanitizer credit. |
| 24 | Construct opponents once at setup and compare setup RNG in the course 0 runs. | R23 → R24 | All three levels agreed on commands and downstream state. Observation failed on car +7cc at −1 (bcbb3ffb vs bcbb3ffc). V1 wrong first weapon and steering at 796. Max grid mismatched P0 upgrades and three purchases despite 270 exact draws. |
| 25 | Add configurable frontend smoke observations and roster assertions. | R24 → R25 | Harness extension only. |
| 26 | Decode the course 4 holdout, including writes to car +a39, and diagnose with private fixed rosters. | R25 → R26 | Initial decoder rejected the clear at 1156. The diagnostic showed wrong up vector at 1112, latch at 1154 and original-input steering at 2244. No setup credit. |
| 27 | Inspect the 4790 exit and 421d70 loader order. Test layer assignment on stacked triangles. | R26 → R27 | Synthetic navigation passed. Resource 4's six boosters map to layers 0, 0, 0, 1, 1, 1. See [route](MCR-14-ROUTE.md) and [rear pulse](MCR-14-TACTICS.md). |
| 28 | Read cached orientation and exact bounds. Require strict inventory equality on independent repeats. | R27 → R28 | Rerun with the expanded v2 projection below. |
| 29 | Extend CPU v2 to course 4, loadouts and the crowded grid. | R28 → R29 | V4–V6 pass offline and live. Course 4 repeat rejected provenance. Original-input decisions match but native contact latch diverges at 1154 and steering at 1156. High-budget HP 60 vs 140 and first front level 3 vs 5. Stale roster test fails. |
| 30 | Check primary and repeat provenance separately. | R29 → R30 | Course 4 strict repeat passes. Refuse a missing repeat marker or a marked primary. |
| 31 | Recheck 0x45c384 and the rear price reader. Repeat offline and live, run six frontend sessions. | R30 → R31 | Course 4 and V1 purchases agree after using 5.0f and pricing the current level. All six frontend sessions relaunch. Stale RNG and non-dyadic threshold tests fail. Grid fourth place renders red instead of yellow. |
| 32 | Test actual threshold neighbors and purchase RNG. Add pool projection. | R31 → R32 | Roster and CPU tests pass. The old V1 trace lacks the required pool stream. |
| 33 | Diagnose incomplete human laps in the R29 sweep. | R32 → R33 | The keyboard generator kept steering from a contact flag which humans never clear. Ignore this flag only in the QA pilot. First Easy rerun passes before interruption. |
| 34 | Exercise last eligible layer object, mutate slot records and repeat the grid. | R33 → R34 | CPU regression and eight Python race-command tests pass. See [grid](MCR-14-RESULTS.md#maximum-roster-cpu-decision-comparison). |
| 35 | Repeat the release sweep and variable rosters. | R34 → R35 | All 105 full-grid sessions and ten model, default and maximum settings sessions pass. See native coverage below. |
| 36 | Correct HUD color and require object identity for high-budget captures. | R35 → R36 | Six sanitizer tests and two crowded runs pass. V9 first mismatch at tick 0, slot 0 lifetime 1073741823 vs 1073741822. |
| 37 | Run the initial object clock before tick 0. | R36 → R37 | V9 offline and live pass. The UI runner rejects a requested extra screenshot beyond 240 s before launch. Preserve the failed plan. |
| 38 | Repeat V9 independently and rebuild clean. | R37 → R38 | Strict repeat passes, 963 samples × 192 fields. |
| 39 | Repeat the full sweep after pool correction. | R38 → R39 | See native coverage below. |
| 40 | Run the Easy finish script in the bounded UI runner. | R39 → R40 | 20261212T160044Z-3083761 had stalled at vehicle selection. R37 never launched. R40 reaches results but the validator expects the wrong shutdown marker. Preserve all attempts. |
| 41 | Compare Hard effects capture to V6. Run graph checks. | R40 → R41 | Four telemetry bytes differ, starting at byte 849927. The shim sets the screenshot flag. Requiring all four bits and no other change passes. The frontend quote check failed after a money-slider correction. |
| 42 | Validate finish trace and transitions. Reconstruct 0x41b1c0 and UI rows. | R41 → R42 | [UI observation](MCR-14-RESULTS.md#natural-versus-results) through the return to the game menu. Added mutations for missing rows, changed counts and stray screenshot flags. |
| 43 | Rebuild presentation and regenerate the frontend audit. | R42 → R43 | Two interrupted development builds. The concurrent core build linked the new award test against the pre-R42 library. Discard that result. |
| 44 | Retry changed targets and the six private frontend sessions. | R43 → R44 | Graph regenerated with updated source quote. Easy P0 finishes, sees both correct score panels, returns and relaunches. Dev test process and Hard smoke interrupted. The menu copy was one redraw early. |
| 45 | Require a successful clean core build before launching validation. | R44 → R45 | Old build failure blocked the queued validation. |
| 46 | Reconfigure clean core with ccache and rerun from scratch. | R45 → R46 | See validation below. |
| 47 | Exclude occupied P0 paint and assert exact R40 totals on relaunch. | R46 → R47 | See validation below. |
| 48 | Finish clean core validation independently of the interactive shell. | R47 → R48 | R46 stopped at build step 130. Retry in a bounded local service with a separate log. |
| 49 | Run full dev validation, sanitizers and sweep. | R48 → R49 | R47 dev stopped during CTest. Repeat the whole preset. |
| 50 | Finish private 640×480 frontend checks. | R49 → R50 | R47 Easy finish passed before interruption. R50 runs the five remaining cases in new private directories. |
| 51 | Run the [unfiltered certification suite](../../docs/QA-HARNESS.md#run-a-comparison-suite) after the source commit. | R50 → d6b7659 | 74/74, including 11 strict repeats. See [candidate validation](#candidate-validation). |
| 52 | Check the evidence update and repeat certification on the review head. | d6b7659 → draft head | The PR report identifies the exact head, result and report hash. |
| 53 | Reproduce the Hard Stallion failure at the HUD boundary and trace key 362. | e6d39f0 → local correction | [Failure, correction and replay](MCR-14-RESULTS.md#hard-course-0-shadow-and-audio-regression). |
| 54 | Correct the vehicle clips and isolate each driver's tire trails and audio. | R53 → local correction | [Recorded output and full-grid replay](MCR-14-RESULTS.md#vehicle-loops-and-wheel-trails). |
| 55 | Measure garage upgrades with and without opponents. Draw each boosted driver's exhaust. | R54 → local correction | [Stallion acceleration and flame checks](MCR-14-RESULTS.md#stallion-launch-and-nitro-exhaust). |

R2–R50 are successive edits on top of the same base, before the first
milestone commit. The ignored directory `analysis/raw/mcr14/` retains
the R4, R5, R6, R8 and R10 JSON comparisons, R11 repeats, build logs
and frontend runs. The unchanged archived baseline and the candidate
are separate checks. Reproduce using the [test guide](../../docs/QA-HARNESS.md#native-versus-controller).

## Baseline validation

The untouched archive of 6497435 passed the documentation and inventory
checks and all 74 certification rows, including all 11 repeats, H1–H6,
N1–N4 and E1–E4. SHA-256 of the local report
`baseline/archive-cert2.json` is
`c6a43280bf07a86ad6447826ce84500cda7ace23c0f4c9e8f3a2b7e4fd889df6`.
The first archive attempt lacked the link to private runner evidence
and rejected 42 cases. The original working-directory validation
overlapped edits. Both builds succeeded. Core CTest returned 8 for a
stale inventory check and dev returned 8 for the newly created setup
note missing from INDEX. Both failures were caused by edits in progress.
Both skipped the missing historical projection and five tests requiring
Unicorn absent from system Python. Core also disables MSD. The first
working-directory profiles passed synthetic 13/13, cached 50/50 and
certification 74/74. These results do not certify the final candidate.

The separate clean clone of the same starting commit passed dev
(202 passed, historical projection skipped, 169.48 s) and core
(194 passed, historical projection and local integration skipped,
MSD disabled, 217.51 s). The viewer was unavailable at the time of the
core integration test. See private `baseline/clean-{dev,core}.log`.

## Driving specification

For the executable above, addresses here are VAs, image base 0x400000.
The [setup](MCR-14-SETUP.md), [mode evidence](MCR-14-MODES.md),
[route loader](MCR-14-ROUTE.md), [tactics](MCR-14-TACTICS.md) and
[finish state](MCR-14-RESULTS.md) delimit the implemented scopes.

1. The participant flag mask 2 selects the call at 0x420250. The
   coordinator dispatches in slot order before motion. The initialization
   call and ticks divisible by four refresh the command. The other three
   ticks reapply the retained binary32 steering and throttle and 32-bit
   buttons at 0x403899. Refresh ends at 0x403ddd. P0 polls every six ticks.
2. 0x403910..0x4039ef reads the signed segment index implied by the
   current record and progress. When progress trails that record, compare
   the primary forward walk through the checkpoint and the reverse walk
   to its first occurrence. Use the shorter reverse walk if applicable.
   0x403a47..0x403ba9 expands the profile's path through the signed
   links. A fork retains a selection based on the low 16 bits of the
   truncated forward-X product and the profile threshold. Invalid links
   and unreachable cycles fail explicitly in native code.
3. The controller start flag at +0x178 changes after tick 359
   (0x42104a..0x421061). Pre-start requests counter longitudinal drift.
   After release, no segment gives the difficulty throttle. Otherwise
   0x403df0 projects the far line at the profile fraction. 0x4043c0
   excludes self, inactive or airborne candidates and applies distance
   and forward tests. The closest entry can alter aim when armed even
   if the separate front firing tests reject it. 0x404bb0 scans type-3
   objects on this layer. Course 0 has no such objects.
4. 0x403f93..0x4040d7 clips toward the inset ends of intervening
   segments, far to near. Steering uses lateral divided by forward,
   vehicle scale and profile gain, with the signed behind-target branch
   and unit clamp. The apparent throttle writes at 0x404193 and
   0x4041c7 fall through to replacement. Reverse additionally reads
   accumulated barrier time, speed, longitudinal impact and lateral
   acceleration. Positive stuck recovery remains unverified.
5. Higher front slots take priority at 0x403c4d..0x403cc5. The
   eligible count must exceed the adjusted delay and a non-automatic
   weapon must have negative cooldown. The shared shot manager consumes
   requests after contact. 0x40cd75..0x40cdb8 refills after qualifying
   crossings. Initial P1 ID 2 has level and multiplier one, no rounds
   until first crossing. Easy stays below the delay. Medium fires at
   1776 and Hard at 1652 and 2892. None draws gameplay RNG inside the
   decision boundary. The existing post-route movement scale applies to
   both cars. Wider tactical activations and RNG streams remain separate.

## Causal corrections

- The grid threshold comes from setup at 0x40d6a8. The first up vector
  is published by movement at 0x409537. Barrier duration and longitudinal
  response follow 0x409a04, 0x409e98..0x409eb2 and the reset at 0x409ecc.
- 0x40905d..0x40909c stores both rotated displacements as doubles before
  adding the turn center. Reassociating the addition loses precision on
  shallow arcs. The exact decision comparison catches the effect even
  when ordinary position budgets accept it.
- 0x411492..0x4114ae accumulates squared components on the x87 stack,
  takes the square root, then stores binary32. Medium's first shot has
  direction (−0.9988764524459839, −0.04738978296518326, 0). Rounding
  each product early gave a norm of 0.9999999403953552 instead of 1.
  The shot diverged immediately by one bit per planar component. The
  displacement used at 0x40d215..0x40d28f changed P0 VX by 2.21129e−6
  at impact. The native intermediate now uses double. See the unit
  vector regression in `tests/fun_projectile_expiry_test.cpp`.
- Hard's P0 health reaches −5 at 2947. At 3067 the original restores
  60 health and sets +0xa0c to −1 (0x40ab62). Native retained 1.
  The shared session now clears the source at reactivation. See
  `tests/time_trial_session_test.cpp`.

## Parity matrix v2

V4–V6 share the 11,000-credit V2 settings and controls. Resources
266/267 are model 0, paints 0/1. Controller profile 24, slot 1, no
rear or extra. CPU1 shim SHA-256
`c2e5b13da3dbd7179c7563fd1234f8040272dbb647f20d1900dabb376c1cf8e7`.
The R10 producer is
`73f5e7415f17afb2d80fc78e82f8503439d202133b6e29c8d6021694d39ad111`.
All three natural repeats are strict across the declared projections.
Each offline pass compares 4,002 pre-motion observations and decisions
on both original and native inputs. Each live run supplies P0 keys only.
The 4,003 post-state and grid samples include ordered unshielded damage,
applied controls, lap and finish lock. Continuous car fields retain
1e−6 where declared. Ordered projectile positions and directions retain
the Fun grid 2e−5 budget. Decision values require exact bits.

| Row | Level | Original / independent repeat | Offline / live | Damage requests | Ticks with shots | Largest state error |
| --- | --- | --- | --- | ---: | ---: | --- |
| V4 | Easy | 20261212T134908Z-2996336 / 20261212T135340Z-3001339 | pass / pass | 88 | 0 | P1 Y 5.33e−15 |
| V5 | Medium | 20261212T140249Z-3009969 / 20261212T141047Z-3017868 | pass / pass | 57 | 32 | P1 Y 4.55e−13 |
| V6 | Hard | 20261212T140656Z-3013962 / 20261212T141721Z-3023248 | pass / pass | 62 | 115 | P0 Y 3.73e−8 |

This comparison checks exact shot slot ordering and ownership, with damage
derived from the cause and clock for these unshielded, non-simultaneous
events. It does not disambiguate multiple hits on one victim in one update.
At R10 full native cosmetic RNG, purchase generation, different starting slots,
rare recovery branches and unrestricted eight-car comparisons remain open.

## Entrant and object ordering

All addresses in this section are VAs for the baseline executable above.
Subtract `0x400000` to obtain the RVA. The [setup investigation](MCR-14-SETUP.md)
and [mode contract](MCR-14-MODES.md) distinguish the controller profile
from the menu difficulty.

- **Inferred and corrected in R21.** The Versus slider starts at 362
  with a 100-pixel travel. The handle offset is 23. The original plan
  clicks 386, giving step 1 and 11,000 credits. A model 1 (10,000)
  with weapon 3 (1,000) could not be acquired on 10,000 credits.
  A click at 486 can select step 101 and 162,000. A click at 380
  selects the actual default of 10,000. The recorded contracts are
  retained, including earlier labels. The interpretation is based
  on slider arithmetic and purchases, not a direct memory read of
  the money field.
- 0x403645..699 reads weapon definition bytes +6, +4, +5 and interval
  +0x24 from rows initialized at 0x4108d7..de9. The controller uses
  homing, reflection, terrain and automatic flags in that order.
  A successful rear deployment raises +0xa38 at 0x40b1e5. A refresh
  can clear it at 0x403d71. Smoke reserves four wheel emitters per
  driver at 0x41ff19..39. The arena address in observed runs is
  0x21a614 with 0xbb8 bytes per car. The setup fraction uses only
  the low 14 bits. Alternate layouts have not been established.
- 0x4200b9 skips initial pickup placement only in Time Trial. The
  table at 0x42194e..7d contains 5 at 0.15f, 9 at 0.1f and a
  sentinel. 0x421b2a..40 selects it outside mode 2. 0x421b53..d48
  truncates area times density and draws four words per attempt.
  0x421caa..d13 rejects positions near participants or prior objects
  before calling 0x40f630. The 0x4206ea branch skips Fun replacement
  at 0x42076c. The native attempt limit of 4,096 is a guard against
  malformed courses. Float area rounding and dense occupancy remain
  unverified beyond the compared setup sequences.
- 0x40f060 builds 32-byte rows. Definition 5 has dispatch key 20,
  radius 0.04 and cue 418 (0x40f1c5, 0x40f1e5, 0x40f1f7).
  0x40fcf2 dispatches to 0x40fe00 which calls 0x40eb50 with event
  0, consumes the object and reaches the cue at 0x41001c..2f.
  Definition 9 dispatches key 21, event 4 and health restoration at
  0x410034. 0x40eb68..b8 increments the count and combo, resetting
  the latter first if the timer is nonpositive. The timer becomes
  trunc(3 × 120 / 2). Movement at 0x4095e9..fe decrements even
  negative timers. V4 P1’s event 0 is at 1042 (count and combo 1,
  clock 180). V1 P0’s event 0 is at 882.

- 0x4204ec calls 0x40f900 during initialization too. The decrement
  at 0x40fa62..66 precedes expiration. V9 distinguishes this from
  starting at tick zero. New rear objects have their full initial
  lifetime on the deployment update. See the asset-free
  `fun-vehicle-collision-pass` test.

## Expanded parity matrix

V7–V9 are natural Easy races with one human, seed 10000, model 0 and
one lap. Use the [capture and replay guide](../../docs/QA-HARNESS.md#native-versus-controller).
The settings, route, inputs, native producer SHA-256, plan and manifest
hashes are retained in each private comparison. These rows supplement
the original 74 cases. They use the v2 budgets above, with strict
independent repeats, exact setup draw order and discrete equipment state.

| Row | Original / independent repeat | Settings and coverage | Offline / live |
| --- | --- | --- | --- |
| V7 | 20261212T154502Z-3069236 / 20261212T154842Z-3072388 | Course 4 holdout, 11,000, profile 24. All 4,002 decisions, 113 setup draws and 70 damage requests. Checkpoints 0/1/2/0 at 385/887/2938/3555. | pass / pass after R31 |
| V8 | 20261212T142852Z-3033857 / 20261212T155606Z-3079394 | Course 0, 11,000, seven CPUs. 270 setup draws and 2,814 decisions over 402 steps. Damage not exercised. Complete pair stream through tick 40 only. | pass / pass, [details](MCR-14-RESULTS.md#rebuilt-core-and-strict-repeat) |
| V9 | 20261212T162930Z-3098172 / 20261212T163301Z-3101460 | Course 0, 162,000, profile 24, CPU model 7. 108 setup draws, 962 decisions, 600 object slots through 960. | pass / pass after R37 |

Maximum absolute live race errors are P1 Z 1.1920928955078125e−7
in V7 and P1 X velocity 5.329070518200751e−15 in V9. No applied
input or object differences were observed.

V7 includes the repair at 544 and pickup events at 704 and 890.
The independent holdout exposed the R26 orientation, layer selection and
contact mistakes. It became a regression after diagnosis. V9 adds the
rear and Nitro positive control missing from V4. P1 requests Nitro at
480, 656 and 808. The last request arrives during the active timer.
Deployments at 792 and 916 use slots 10 and 4 with acknowledgements
at 796 and 920. P0 consumed slot 4 at 882. Compare [tactics](MCR-14-TACTICS.md)
and [roster setup](MCR-14-SETUP.md). No general claim about unseen seeds,
Jumpjet decisions, simultaneous kills or cosmetic RNG follows.

## Native coverage

R29 used a keyboard pilot for P0. It failed to finish Easy courses
7/24/26/30/34, Medium 9/26 and Hard 7/12/19/24/25/34 while the seven
computers finished. Additional model and high-budget runs also stalled
P0. R33 changed the keyboard generator alone. It sees the same contact
byte on every later frame because P0 has no CPU refresh to consume it.
The simulation and CPU drivers still see the actual byte.

R35 release SHA-256
`13860e35c30927820003b82394fdfb7916722b3c0f9a350f7d7d312e1035ac46`
ran 35 courses × three levels with seven live CPUs, one lap, 11,000
credits, model 0, seed 10000 and a 16,000-tick limit. All 105 sessions
ended with P0 finished and all CPUs moving. Six of seven CPUs finished
before human runout on Easy 28, Medium 25/31 and Hard 10/15/27.
All seven finished on the other 99 courses and levels. This is native
lifecycle coverage. There is no Original trajectory comparison on those
other 33 tracks.

Additional native controls use model i from 0 through 7, upgrade i mod 6,
1 + i mod 7 computers, course 4i, 162,000 credits, Medium and seed
25743 + i. The maximum-settings sample uses Hard course 4, 7 computers,
model 7, upgrade 5, 162,000 credits and 8 laps. The default race uses
Medium course 0, 7 computers, 10,000 credits and 4 laps. Both use seed
10000. A separate Clang ASan/UBSan build ran six focused regressions and
Hard courses 0 and 4 with seven opponents without diagnostics (R36).

R39 SHA-256 `62995e286c896eaa800f5f98a4b78b64f9c051b5c8bd1a6f850a085a1a393116`
reproduces all 115 R35 summary lines byte for byte (13 exits of 0).
The three 35-course sweeps consumed 32.927, 31.984 and 29.766 user CPU
seconds respectively alongside a clean build. The eight-lap session
ends at tick 21124 with front/rear/extra decreases of 295/144/139.
These are counters in a headless run, not a graphical frame-rate claim.

## Candidate validation

The implementation and its tests are at
`d6b7659fbeb2e147cc845d30a4e96d0a392568e7`. The V4–V9 CTest comparisons
used that source on both presets. The [reproduction guide](../../docs/QA-HARNESS.md#native-versus-controller)
covers the private inputs, command phases, release sweep, sanitizers and
frontend. Use the same local oracle environment as the baseline.

| Round | Check | Result |
| --- | --- | --- |
| 48 | Core clean build, preset and CTest | 220 passed, 1 skipped, 1 disabled, 244.07 s. Includes 20 CPU comparisons and 22 local asset or canonical appearance tests. |
| 48 | Unfiltered synthetic and cached suites, mcr.oracle-suite.v1 | 13/13 and 50/50. Neither profile certifies the branch. |
| 49 | Dev clean build at R38, rebuilt after final edits, preset and CTest | 227 passed, 1 skipped, 468.91 s. Includes 20 CPU comparisons and 24 local asset or canonical appearance tests. |
| 49 | Clang 23.1.5 ASan and UBSan with leak detection | 6/6 focused regressions. Hard courses 0 and 4 finished at ticks 3435 and 3918, all seven CPUs finished in both. No diagnostics. |
| 49 | Release sweep | All 13 commands returned 0 and all 115 summaries matched R39 byte for byte. Easy, Medium and Hard consumed 17.163, 16.685 and 17.561 user CPU seconds respectively. |
| 47, 50 | Isolated native frontend | 6/6. Easy finish, Hard pair, Easy and Medium full grid, zero opponents and high budget. See [results and presentation differences](MCR-14-RESULTS.md). |

All commands in this table exited 0. The historical
`native-race-projection-local-capture` was unavailable on both presets.
Core disables `msd-local-asset`, which passed on dev. The mandatory CPU
comparisons all ran. Draft CI skips do not contribute to these results.

| Binary | SHA-256 |
| --- | --- |
| Core replay | `8a3bd228e0b95d8c46dc5b1fcb2df85f56296233f9d1e8a953753087ca2f98ec` |
| Core grid comparison | `450ccd70affa4424936b1c054b092a7e05c4fbbcbdfbdfe3a3c273f189f168e9` |
| Release sweep | `00e27b414216b4038b6027dfb54034aa996824824dec04ee4d027a3ce253489a` |
| Dev frontend | `9ea6c341032a030f480055b766bd1b2a54248e32838af1a9ab261b2a283254ce` |

R51 on `d6b7659` ran the full [suite](../../docs/QA-HARNESS.md#run-a-comparison-suite)
with `--profile certification --build build/core --json`. Local report
`analysis/raw/mcr14/r51-certification.log` SHA-256
`3951536840f665235c4990003ce56874ba0cc21f66561893b26ac63d70873a7e`.
The unfiltered `mcr.oracle-suite.v1` result was `certified=true` in
71.253486 s, exit 0. All 74 baseline rows ran and passed in the
same order. Zero invalid, divergent or missing cases. Overlapping
coverage counts for H1–H6 are 24/5/16/34/40/5, for N1–N4 2/5/6/7
and for E1–E4 15/1/8/4.

The strict repeats were `repeat`, `repeat-route-c0_start_return`,
`repeat-n1`, `repeat-n1-control`, `repeat-r225`, `repeat-n2-recovery`,
`repeat-n3-busy`, `repeat-n3-persistent`, `repeat-e1-layer`,
`repeat-computer-lap` and `repeat-n4-keep`. The CPU v2 comparisons
are additional CTest cases. Certification covers the inherited matrix.
