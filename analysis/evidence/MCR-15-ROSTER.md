---
title: "MCR-15 Championship CPU roster construction and initial shopping"
summary: "Pinned x86 evidence for single-player and local-multiplayer participant fill, CPU identity cursors, names, paint, starting money, initial car selection, and purchases."
category: evidence
status: current
tags:
  - MCR-15
  - championship
  - cpu
  - roster
  - reverse-engineering
---

# MCR-15 Championship CPU roster construction

## Provenance and scope

- Investigation date: 2026-12-13
- Exact game edition: hash-pinned Asphalt Duell build
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Static evidence: `objdump -d -Mintel` over the pinned PE32; image base `0x400000`.
- Relevant RVAs: `FUN_00418da0` (`0x18da0`), `FUN_00419000` (`0x19000`), `FUN_0041bfa0` (`0x1bfa0`), `FUN_0041b4a0` (`0x1b4a0`), `FUN_0044f060` (`0x4f060`), `FUN_0044f990` (`0x4f990`), `FUN_00421f10` (`0x21f10`), `FUN_0041fce0` (`0x1fce0`).
- Scope: fresh single-player Championship (mode 1) and local Multiplayer Championship (mode 5) participant construction, initial CPU setup, and the shared start-grid path. The promotion replacement caller is identified but not reconstructed here.
- Static instruction observations are distinguished from frontend observations and unverified gameplay behavior below.

## Entry counts and eight-row fill

`FUN_00418da0` reads the entry descriptor at VA `0x418e0a–0x418e54`. Its `+0x1c` dword becomes coordinator `+0x304c`; the function stores `8 - +0x1c` at `+0x3050` (`0x418e2f–0x418e3a`). It also copies descriptor `+0x14` to mode field `+0x3034`, byte `+0x18` to `+0x3024`, and descriptor dword `+0x00` to `+0x3028` (`0x418e40–0x418e58`). The total participant count represented by `+0x304c + +0x3050` is eight.

The selector jump at `0x418f27–0x418f45` has a local-multiplayer branch. When `+0x3024` is set, the branch at `0x418f4c–0x418f93` writes mode 5, zero to `+0x3038`, 10 to `+0x303c`, 11,500 to `+0x3040`, 4 to `+0x3044`, and 1 to `+0x3048`, then calls `0x4351a0`. The branch subsequently calls `FUN_00419000` at `0x418f95`. This is direct static evidence that this local route configures mode 5 and a starting balance of 11,500; it does not identify all front-end choices that reach the branch.

`FUN_00419000` initializes the remaining rows and visits eight 0x6c-byte participant records (`0x4190c2–0x419106`, `0x4191dd–0x419304`). Rows from index `+0x304c` through 7 have their active marker cleared and selected fields set to `-1` or zero before CPU fill. During the later eight-row pass, a row whose active byte at row `+0x00` is already nonzero is treated as occupied; its balance at row `+0x4c` is set from coordinator `+0x3040` (`0x41922a–0x4192f6`). Empty rows are passed to `FUN_0041bfa0` with the current cursor profile and coordinator `+0x3040` (`0x4192cd–0x4192e9`). Thus the static construction contract fills each unoccupied row through row 7, subject to the mode exclusions below.

For ordinary selector values, `FUN_00419000` skips automatic CPU construction for modes 3, 7, 8 and 9 (`0x4192b9–0x4192c6`). Modes 1 and 5 take the sequential CPU construction branch. Combined with `+0x3050 = 8 - local_count`, this yields a static eight-participant roster: occupied human rows plus CPU rows filling remaining slots. For one through four local humans, the corresponding static fill is seven through four CPUs. The frontend admitted player-count choices 1, 3 and 4 in a menu capture ([FRONTEND-GARAGE-ROUTES.md](FRONTEND-GARAGE-ROUTES.md#other-controls-and-exit-box-outcomes-g6-g8)); that capture does not prove those counts reached a natural mode-5 race.

## Identity cursor and names

`FUN_00419000` initializes profile cursor `+0x339c` from coordinator `+0x3048`: values 0, 1 and 2 map to 0, 11 and 22 (`0x4191af–0x4191d7`). The mode-5 entry branch above explicitly sets `+0x3048 = 1`, so its fresh profile cursor begins at 11. For modes 1 and 5, the standard empty-row branch passes the current `+0x339c` to `FUN_0041bfa0` and increments it by one before the call (`0x4192cd–0x4192e9`). There is no random profile draw or duplicate scan in this branch. Fresh CPU profile IDs are consecutive from the selected cursor, in participant-row order. The starting cursor's relationship to each single-player difficulty is not established by this instruction slice; do not infer it from the field's numeric values alone.

The mode-6 branch is different: it draws candidates at `0x419254`, scales the 15-bit result into profile IDs, checks for an existing profile in all eight rows, and retries duplicates (`0x419254–0x4192a3`). That Versus random-without-replacement path is not the mode-1/5 fresh roster path.

Human and computer identity fields are separate. The human setup copies its name/profile index to row `+0x04` and uses `FUN_004401b0` to obtain the name (`0x418eb5–0x418efb`). CPU construction writes its profile ID to row `+0x08` (`0x41bfc2–0x41bfd5`) and `FUN_0044f990` returns the corresponding computer name, copied to row `+0x58` (`0x41c085–0x41c0b0`). Static table analysis in [MCR-14 results](MCR-14-RESULTS.md#driver-identity-and-result-layout) maps the 64 profile IDs to the executable's aligned name strings. The profile ID is the stable computer identity used by this setup path; a name alone does not demonstrate a special personality.

The cursor `+0x339c` is also saved as the computer-name cursor in Single Player campaign saves (`+0x80` in the profile record). The saved Championship reader restores it together with all eight participant records; see [saved Championship](FRONTEND-LOAD-CHAMPIONSHIP.md#static-reading). This establishes serialized identity state for that save path, not which drivers survive a natural league transition in mode 1 or mode 5.

## Row fields, paint and starting balance

`FUN_0041bfa0` builds a CPU row at `0x41bfa0–0x41c11a`. It stores the selected profile ID at row `+0x08`, zeroes the points field at `+0x50`, initializes equipment fields, computes the car/category with `FUN_0044f880`, invokes the setup/purchase routine `FUN_0041b4a0`, and copies the profile-indexed name to row `+0x58`.

For modes other than selector 6, `FUN_0041bfa0` copies its passed money argument into row `+0x4c` (`0x41bfdb–0x41bfea`). The mode-1/5 caller passes coordinator `+0x3040` (`0x4192cd–0x4192e9`). In the mode-5 branch this is the statically assigned 11,500. The equivalent Single Player Easy game menu also visibly showed 11,500 credits and displayed car selector models 0–7 ([FRONTEND-GARAGE-ROUTES.md](FRONTEND-GARAGE-ROUTES.md#car-selector-0x78)); other Single Player difficulty balances were not established by that capture.

The human paint value occupies row `+0x10`; `FUN_00419000` visits the eight records and fills only paint values initially equal to `-1`. It starts at 1, scans all eight rows for a collision, and selects the first unused positive value (`0x4191dd–0x419226`). Existing human paints survive. The fresh CPU constructor is passed a zero for its optional alternate paint-selection flag (`0x4192ab–0x4192b2` and `0x4192d3–0x4192e9`), so this outer roster pass owns fresh paint assignment. A separate constructor call during promotion passes one at `0x41a102–0x41a119`, allowing its paint routine at `0x41c0bf–0x41c110` to choose a free value. Promotion eligibility and the replacement budget are outside this note.

## Mode-specific CPU car affordability and shared shopping path

Fresh mode-1 and mode-5 CPUs use the same row constructor and shopping routine as Versus, but the car affordability threshold differs by selector. At `0x41b510–0x41b52c`, selectors 1 and 5 select local constant index 1; selector 6 selects index 2. `FUN_0044f060` at `0x44f060–0x44f074` returns `0x46d000 + 0x38 * profile_id` and ends in a plain `RET`, leaving its caller-pushed profile argument on the caller stack. Following the x86 stack adjustments at `0x41b4a0–0x41b54e`, selector 1/5 loads multiplier 35 and addend 60, while selector 6 loads multiplier 45 and addend 35. The positive profile word at row `+0x34` is scaled with the `0x80010003` multiply/shift sequence and sign correction. With in-range profiles, the thresholds are:

| Selector | Percentage | Budget threshold |
| --- | --- | --- |
| 1 or 5 | `60 + floor(profile_word * 35 / 32767)` | `floor(percentage * row_balance / 100)` |
| 6 (Versus) | `35 + floor(profile_word * 45 / 32767)` | `floor(percentage * row_balance / 100)` |

The scaled money threshold is computed at `0x41b566–0x41b586` using signed multiply/divide-by-100 instructions. The mode-1/5 profile percentage runs from 60 to 95; selector 6 runs from 35 to 80. For the observed 11,500 starting balance, selector 1/5 thresholds range from 6,900 to 10,925 credits. These thresholds are only used to choose a profile-specific car from five candidates; `FUN_0044f770` supplies the model prices and the selected model's full price is then deducted from row `+0x4c` (`0x41b588–0x41b5e5`). Do not apply the Versus 45/35 formula to Championship.

After model selection, the rest of `FUN_0041b4a0` builds model-eligible front, rear, special/engine, motor, tire and armor candidates, randomizes their level queue, and applies purchases to the remaining balance (`0x41b5eb–0x41bca7`). The first front candidate is constrained to price at most 1,900; later candidates and the remaining upgrade queue use the common mode-independent path described with its table evidence in [MCR-14 setup](MCR-14-SETUP.md#versus-cpu-roster-and-budgeted-setup). `FUN_0041c120` tail-jumps to `FUN_0044ec20`, so setup purchases consume the current shared LCG state. `FUN_00419000` seeds that state from `GetTickCount` on the local/offline path at `0x41917c–0x4191ac`; the fresh profile sequence itself consumes no random values in selectors 1 or 5.

The shared roster builder and the Single Player captures below cover
initial purchases at all three difficulties. The [local opening matrix](MCR-15-LOCAL.md#local-opening-matrix)
checks all four seat counts. The [prepared comparison](#prepared-shopping-comparison)
also reads the internal queue before and after spending.

## Start-grid initialization boundary

On the fresh non-state-2 route, `FUN_00419000` writes the eight descriptors `[0,1,2,3,4,5,6,7]` to coordinator `+0x337c` and calls `FUN_00419580` (`0x41930a–0x419347`). The standard selector 1/5 race setup goes through `FUN_00421f10` and then `FUN_0041fce0`; the descriptor sidecar selects course start coordinates by row. See the full pointer and call chain in [start-grid data](MCR-10-START-GRID-DATA.md#static-path-and-data-layout).

Assigned descriptors and effective starting positions are distinct.
The fresh Single Player traces below check all eight starting poses.
The [second launch](MCR-15-ACCOUNTING.md#input-only-finish-and-settlement)
checks the result of a new grid order and the [restore pair](MCR-15-RESTORE.md)
exercises saved order. The local menu accepts one through four drivers.
The [mode-5 ledgers](MCR-15-ACCOUNTING.md#completed-paired-comparisons)
check the profile IDs, installed items, credits, grid and movement through
the first finish and the next launch.

## Reproduction

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x418da0 --stop-address=0x419360 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41bfa0 --stop-address=0x41c120 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x41b4a0 --stop-address=0x41bcb2 original/asphalt-duell/AsphaltDuell.exe
objdump -d -Mintel --start-address=0x44f060 --stop-address=0x44f078 original/asphalt-duell/AsphaltDuell.exe
```

These commands reproduce the initial static investigation.

## Original launch comparisons

The initial static investigation above preceded the following first-race runs.
The test uses the pinned executable, synthetic single-driver profile Alpha
(paint 0), controlled seed 10000, normal Single Player menus, first car
purchase, no garage changes and neutral controls. The hook observes race
setup, tick -1 and 481 post-motion samples (0 through 480). It does not
inject participant state. These runs do not test a finish or a promotion.

```sh
python3 -m analysis.qa_harness.championship_capture capture easy
python3 -m analysis.qa_harness.championship_capture capture easy --second
python3 -m analysis.qa_harness.championship_capture check easy --native build/core/mcr_versus_tracks
```

For `mcr.championship-launch.v1`, both runs must admit the same input,
media and independent observations. Check CPU controller binding and
difficulty, profile IDs, all vehicle resources and lap limits. Compare eight
cars' positions, horizontal velocities, yaw, checkpoint, lap counter,
crossing flag and direction counter. Strict repeat first, then native live
CPU decisions with no recorded commands supplied, exact integer fields and
1e-6 absolute tolerance on doubles.

| Difficulty | Original | Repeat | Profiles | Resources in participant order | Laps | Repeat | Native max error |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Easy | 20261213T122635Z-3809840 | 20261213T123139Z-3815423 | 0–6 | 266 267 281 269 283 271 285 273 | 4 | 481 × 80 exact | 1.0842021724855044e-19 P4 VX |
| Medium | 20261213T123701Z-3820800 | 20261213T124220Z-3827216 | 11–17 | 266 280 268 282 270 284 272 286 | 4 | 481 × 80 exact | 5.551115123125783e-17 P1 VX |
| Hard | 20261213T124633Z-3831805 | 20261213T125059Z-3836331 | 22–28 | 266 267 281 269 283 271 285 273 | 4 | 481 × 80 exact | 2.7755575615628914e-17 P3 VX |

The Easy menu images show Single Player, the difficulty dialog, the 11500
purchase screen and 1700 credits left on the game menu. The Easy pair
reported 254 draws at initialization and Medium reported 245. The native course runner constructs
the campaign using the application session and runs the shared race
coordinator. Agreement on pose is indirect evidence for the grid. No
direct comparison of the full queue, cursor or balances is implied.


The extended `mcr.championship-grid.v3` projection also compared 483 × 232
equipment and event fields exactly at setup, initialization and 481 steps
for each pair and the native run. This includes event 0 and repair counts,
combos and timers. No positive pickup event is required by these short cases.
Excluding the seed, ordered RNG caller, input state, value and output state
matched on every draw. Easy and Hard each used 253 draws and ended at
2351169126. Medium used 244 and ended at 2642361335. The comparison uses
`versus_setup.compare_setup` and `cpu_comparison.equipment_fields`.

## Prepared shopping comparison

This is a prepared instruction test on the pinned EXE above. REA and
Ghidra 12.2 batch
`ev_3286f387b8e68fedfe7a2b06dd563ad356b7f671d1dda7b40c9f7f93beff1fa6`
identified the constructor, profile, shopping and restore callers. The
following checks use the actual x86 instructions. Subtract `0x400000`
from each VA for the RVA.

The [probe](../qa_harness/championship_shopping.py) calls the seed setter
at `0x452a24` with zero and the profile initializer at `0x44eec0`, as at
`0x418d77..0x418d7f`. An early probe omitted that startup step. All
affordability words at `0x46d034 + 0x38 * profile` were zero. The
resulting model differences were invalid evidence. See
[MCR-14 setup](MCR-14-SETUP.md) for the two random streams and base rows.

Each case has one active CPU preceded by human rows. `FUN_0041bfa0`
receives the participant, model band, profile, funds and a zero paint
flag. The separate paint allocator is outside this test. The probe
runs the unmodified constructor and `FUN_0041b4a0` in Unicorn,
including `FUN_0044f380` for eligibility and `FUN_0044f730` for mounts.
The native [fixture](../../tests/championship/shopping_test.cpp)
calls the shared roster, shopping, snapshot and installed-price code.

| Control | Coverage |
| --- | --- |
| Constructor | 64 profiles in each of modes 5 and 6 at band zero, plus every profile at each of eight bands in modes 1 and 2. In total 1,152 initializations. The actual provisional load uses band zero. Higher mode-2 bands expose the first lookup in isolation. |
| Balances | Modes 2, 5 and 6 use 11,500. Mode 1 uses 11,500, 16,000, 19,999, 26,500, 32,000, 48,000, 76,000 and 120,000 across bands 0–7. The fixture supplies internal RNG states 10000 or 20000 by profile parity, plus band for mode 1. |
| Spending | Explicit credit additions 0, 1200, 6000 and 250000 followed by `FUN_0041bcc0`. Mode 6 also spends on construction. Mode 2 ends before shopping. After each mode-1 purchase pass call `FUN_0041b4a0(slot, false)` as at `0x41c33d`. The large amounts are synthetic stress inputs. |
| Restore limits | Model 6 has all five rear choices. For each item at each installed level 1–5, fill the other slots, rebuild, spend and rebuild again. |
| Observation | Check the 16 car words, cash, gross installed value from `FUN_0044fce0`, queue count at `+0x3000 + 4 * slot` and every live 12-byte record at `+0x600 * slot`. Compare each call to `FUN_0044ec20` through the jump at `0x41c120` by caller, prior state, output and next state. |

### First differences and repairs

1. Profile 0, mode 1, slot 3, band 2, 19,999 credits and internal
   state 10002 left a front slot empty after shopping. On rebuilding,
   both sides produced 32700 from 10002 and reached 2143089037.
   The original called at `0x41b797`. The native report incorrectly
   labeled that draw with the fresh-car site `0x41b867`. The two
   branches now emit their own sites.
2. Profile 0, slot 6, band 5, 48,000 credits and state 10005 exposed
   an actual purchase divergence. After restoring a partially equipped
   car, the final stress award let the original reach rear level 6
   and continue to 159700 credits with no pending rows. The native
   level-five cap blocked 13 entries. The [restored rear-item rule](MCR-15-RESTORE.md#rear-levels-after-a-restore)
   now applies to purchasing, gross value and persistence.
3. Extending the mode-2 control to every band exposed profile 2,
   band 7, column zero. The original selected model 5 and consumed
   46 draws. The previous native lookup selected model 7 and consumed
   39. At `0x44f8fb`, EAX is still 3 when the first column is
   stored at stack +0x70. Only +0x74, +0x78 and +0x7c receive 4.
   The last row is now 3, 4, 4, 4. At `0x44f92c..0x44f95d` the
   generated word selects the column, then profile parity selects a
   model at `0x46de00`. The affordability loop uses the same parity
   rule in `0x44f970..0x44f98e` and replaces this preliminary model in
   modes 1, 5 and 6. This table correction has no demonstrated impact
   on the usual band-zero load.

The [portable catalog](../../include/mcr/core/vehicle_catalog.hpp)
is shared by human garage choices and CPU purchases. Only the menu
maps front IDs through its display order. `mcr.championship-shopping.v1`
passed with release test SHA-256
`b9cc9a1ef1a4c496eee92c60ed2347b4d05356e8d0207d715f72b52dbf101312`.
All 5,835 snapshots, 134,715 pending triples and 88,570 draws matched
exactly. There were 2,585 explicit shop passes plus 64 initial Versus
passes and 2,098 queue rebuilds. The draw counts by VA were 637 at
`0x41b797`, 2521 at `0x41b867`, 2944 at `0x41b978`, 81923 at
`0x41bb62` and 545 at `0x41bc52`. Each snapshot counts all remaining
rows, including those observed earlier. These are comparisons of
prepared calls. The [league observations](MCR-15-PROGRESSION.md)
separately check the actual sequence of races and purchases.

```sh
cmake --build --preset core --target mcr_championship_shopping_tests
ctest --preset core -R '^championship-shopping$' --output-on-failure
python3 -m analysis.qa_harness.championship_shopping build/core/mcr_championship_shopping_tests
```

## Profile initialization on a fixed car

**Prepared x86 comparison.** At `0x421fe6..0x421ff7` the caller
supplies difficulty, profile, interval 30, participant count, driver
row and car array. `FUN_00403490` stores the row, binds the car at
a stride of `0xbb8` and calls `FUN_0044f060`. The `rep movsd` at
`0x4034df` copies 14 dwords from the selected entry. The second caller
at `0x42006f..0x420088` passes the course, equipment table and race
field to `FUN_00403530`. Difficulty selects constants and integer
arithmetic in this routine. For example the branch at `0x4037e9`
increments the controller's `+0x114` dword only on Hard. The
[parameter table](MCR-14-SETUP.md#difficulty-adjustment) describes
the separate scaling and clamping rules. REA with Ghidra 12.2 resolved
`0x403490`, `0x403530`, `0x404af0` and `0x44eec0`. The 196-instruction
listing for `0x403530` confirms the branch and call sites in the PE.

The [profile check](../qa_harness/championship_profiles.py) runs the
same zero-seed startup as the shopping check, then invokes both
initializers in Unicorn for each of 64 profiles at each of the three
difficulties. Each case uses row 3 of eight, a fresh controller,
an empty route, three empty front mounts and values 1.0 at vehicle
`+0x7d8` and `+0x86c`. The original function calls run through return,
including the call to `FUN_00404af0` at `0x40381e`. The projected
values exclude its address-dependent output at `+0x208`.

All 3,072 raw words matched between the original and
`original_cpu_parameters`. They cover `+0x110..+0x144`, `+0x1ac` and
`+0x1b8`. This includes the startup-generated tail and all generated
profiles 32–63. The test also checks the original pointers, difficulty,
participant and profile before the second call. This establishes the
adjusted fields under the stated setup. Other private fields of the
controller remain outside the check.

The `mcr.championship-profiles.v1` run used native SHA-256
`4d9119f349b84eba3d11a3a2ddfecff9f98a1499585d8bf624817d594fe47944`.
The 192 output lines from `mcr_versus_tracks --profile-parameters`
had SHA-256 `eec098e61108cb023c9d290a3515f1fca4f59df0f787ecefa89bcc2d96c24eb7`.

## Identities across eight leagues

**Observed.** The three [full seasons](MCR-15-SEASONS.md) and their
independent repeats used the same seed. The selector's participant
table begins at `+0x33a0`. For each nonnegative profile in row `+8`,
we compared the NUL-terminated name at `+0x58` with the
[original profile table](MCR-14-RESULTS.md#driver-identity-and-result-layout).
The comparison reads the 20-byte field at launch, before settlement
and after settlement in `circuit_settlement.bin`. The profile sequence
also matched the native accounts throughout each league. A retention
counts the same CPU profile on the same participant row across one
promotion. Starting positions are independent.

| Easy run | Distinct CPU profiles | Retentions | Name reads | Profiles in row order on entering H, excluding humans |
| --- | ---: | ---: | ---: | --- |
| Solo | 35 | 21 | 1680 | 31, 32, 2, 33, 17, 34, 30 |
| Local win | 26 | 22 | 1440 | 23, 1, 20, 17, 24, 25 |
| Local loss | 26 | 22 | 1440 | 23, 1, 20, 17, 24, 25 |

The counts are per recording. All 4,560 reads matched on each pass.
Profile 2 occupied solo row 3 in every league, scored 35,600 points
over 80 races and finished H second with 4900. In local play profile
1 stayed on row 3 for all 80. Both local runs reached H with profile
17 on row 5. It finished second with 5100 in the Alpha victory and
first with 5900 when both humans lost. The change in human inputs
affected the race outcomes. A strong repeat appearance alone does
not establish a fixed ranking or a driver-specific reward.

## Recorded and live controllers

**Differential pass.** The `mcr.championship-grid.v4` comparison
reuses the two original recordings for each of 28 launches. The
[launch checker](../qa_harness/circuit_launch.py) first requires the
same command stream and an exact motion repeat. It runs the eight-car
simulation twice, with the same human key spans. The first pass supplies
the sampled CPU steering, throttle, action bits and contact acknowledgement
at the recorded row and tick. The second pass calls the live controllers
without that stream. Neither pass supplies positions, equipment, target
rows or corrected RNG state. Both use the same race coordinator.

Each short recording contributes one initialization sample at −1 and
481 updates per computer. The Easy drive extends through tick 1800.
Across those pairs the checker compared 178 controller instances
covering profiles 0–34. All 2,848 initialization words and 95,036
per-controller decisions, applied controls and target selections
matched. The target check includes the absence of a target. A matching
selection alone does not demonstrate that an item was used.

| Launches | Pairs | Updates per pass | CPUs | Decisions | Setup draws |
| --- | ---: | ---: | ---: | ---: | ---: |
| Single Player New, three difficulties | 3 | 1,443 | 21 | 10,122 | 750 |
| Single Player Easy drive | 1 | 1,801 | 7 | 12,614 | 253 |
| Easy B–H restores and additional B shopping case | 8 | 3,848 | 56 | 26,992 | 4,548 |
| Prepared lunar resources 36–39 | 4 | 1,924 | 28 | 13,496 | 2,248 |
| Local 1, three difficulties | 3 | 1,443 | 21 | 10,122 | 750 |
| Local 2, three difficulties | 3 | 1,443 | 18 | 8,676 | 729 |
| Local 3, three difficulties | 3 | 1,443 | 15 | 7,230 | 595 |
| Local 4, three difficulties | 3 | 1,443 | 12 | 5,784 | 555 |
| Total | 28 | 14,788 | 178 | 95,036 | 10,428 |

The largest absolute motion difference on both passes was
1.735 × 10⁻¹⁸ in row 5 Y velocity at Easy drive tick 1774. The
largest observation difference was 1.111 × 10⁻¹⁶ in the forward Y
component for row 7 seen by CPU 7 at tick 437 in the League B
[shopping control](MCR-15-RESTORE.md#original-league-b-shopping-control).
The comparison uses the circuit motion policy above. Discrete
fields, including the ordered setup draws, must match exactly.
[Reproduction and report fields](../../docs/QA-HARNESS.md#championship)
separate these tests from the long [race ledgers](MCR-15-ACCOUNTING.md).
The ledgers compare the outcomes of later decisions without recording
every controller's private state through 80 races.

## Which drivers were fastest on the same car?

**Prepared native control.** Using the build from the profile
initialization check, we fixed seed 10000, an eight-car grid,
the initial shopping sequence and all equipment. We replaced only
the parameters of the controller on row 3 or 5 after shopping.
The [diagnostic command](../../docs/QA-HARNESS.md#championship) uses
pilot 24 with the first allowed human input at tick 8400, four laps
and a 60,000-tick cap. We ran DAT 0, 2 and 35 on each difficulty,
for 18 combinations of row, course and difficulty. The test begins
with League A purchases even when using lunar terrain. Reapplying
the actual profile reproduced the baseline race summary in all 18.
Each of the seven trial profiles finished in all 18 conditions.

The course columns count how often the profile finished fastest
among the seven substitutions in that condition. The last column
gives the median number of ticks behind the fastest profile in
each comparison. A first place counts a win against the rest of
the grid in the actual simulated race.

| Profile | Fastest on 0 | Fastest on 2 | Fastest on 35 | First places | Median gap in ticks |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 0 | 0 | 0 | 1 | 813 |
| 1 | 1 | 0 | 1 | 1 | 563.5 |
| 2 | 1 | 1 | 0 | 3 | 464.5 |
| 6 | 1 | 1 | 3 | 2 | 290.5 |
| 17 | 2 | 3 | 0 | 3 | 283.5 |
| 20 | 0 | 0 | 2 | 3 | 470.5 |
| 24 | 1 | 1 | 0 | 2 | 628.5 |

On Easy DAT 0, profile 17 finished row 3 in 10,687 ticks against
11,341 for profile 0. Profile 1 was fastest on row 5 at tick 10,903.
Profiles 6 and 17 each led five trials overall. Only 6 led a trial on
the Moon among those two. Profile-specific parameters affected
performance on equal equipment, and the result depended on the
course and row. Interactions with other cars can change after the
substitution. These 126 simulations cannot establish a universal
ranking, predict an individual race or establish that the original
executable would have the same finish time for a substituted profile.
